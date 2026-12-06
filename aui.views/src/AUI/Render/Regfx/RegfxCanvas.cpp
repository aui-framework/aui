/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */


#include "RegfxCanvas.h"
#include "RegfxBackend.h"
#include "RegfxTexture.h"

#include <AUI/Logging/ALogger.h>
#include <AUI/Render/FontAtlas.hpp>
#include <AUI/Traits/callables.h>
#include <glm/gtc/matrix_transform.hpp>
#include <regfx/path.hpp>
#include <cmath>
#include <cstring>

static constexpr auto LOG_TAG = "RegfxCanvas";

namespace {

regfx::Color toRegfx(const AColor& c, float alphaMultiplier = 1.f) {
    return { c.r, c.g, c.b, c.a * alphaMultiplier };
}

regfx::Matrix2D to2D(const glm::mat4& m) {
    return regfx::Matrix2D(m[0][0], m[0][1], m[1][0], m[1][1], m[3][0], m[3][1]);
}

bool same(const regfx::Matrix2D& a, const regfx::Matrix2D& b) {
    return a.a == b.a && a.b == b.b && a.c == b.c && a.d == b.d && a.tx == b.tx && a.ty == b.ty;
}

regfx::Rect toRect(glm::vec2 pos, glm::vec2 size) {
    return regfx::Rect::MakeXYWH(pos.x, pos.y, size.x, size.y);
}

regfx::BlendMode toBlendMode(Blending b) {
    switch (b) {
        case Blending::NORMAL: return regfx::BlendMode::SrcOver;
        case Blending::ADDITIVE: return regfx::BlendMode::Plus;
        case Blending::CLEAR: return regfx::BlendMode::Clear;
        case Blending::INVERSE_DST:
        case Blending::INVERSE_SRC:
            AUI_DO_ONCE { ALogger::warn(LOG_TAG) << "INVERSE_DST and INVERSE_SRC blending are not supported by regfx"; }
            return regfx::BlendMode::SrcOver;
    }
    return regfx::BlendMode::SrcOver;
}

/**
 * @return the color the solid brush draws with
 */
AColor solidColor(const APaint& paint) {
    AColor c = paint.color;
    c.a *= paint.opacity;
    if (auto b = std::get_if<ASolidBrush>(&paint.brush)) {
        c = b->solidColor * c;
    }
    return c;
}

void warnOnce(const char* what) {
    static std::mutex mutex;
    static std::set<std::string> reported;
    std::lock_guard lock(mutex);
    if (reported.insert(what).second) {
        ALogger::warn(LOG_TAG) << what;
    }
}

}   // namespace

RegfxCanvas::RegfxCanvas(RegfxBackend& backend, _<RegfxRuntime> runtime)
  : mBackend(backend), mRuntime(std::move(runtime)) {
    mCanvas.setContext(&mRuntime->context());
}

RegfxCanvas::~RegfxCanvas() = default;

void RegfxCanvas::begin(regfx::Arc<regfx::Texture> surface) {
    mCanvas.setSurface(std::move(surface));
    mBaseSaveCount = mCanvas.getSaveCount();
    mApplied = regfx::Matrix2D();
    mStack.clear();
    mStates.clear();
    mTransform = mBaseTransform = glm::mat4(1.f);
    mOpacity = 1.f;
    mHasSurface = true;
}

void RegfxCanvas::encode(regfx::CommandBuffer& commandBuffer) {
    if (!mHasSurface) {
        return;
    }
    mCanvas.encodeCommands(&commandBuffer);
    mCanvas.reset();
    mHasSurface = false;
    mStack.clear();
}

regfx::Matrix2D RegfxCanvas::currentMatrix() const {
    return to2D(getTransform());
}

void RegfxCanvas::syncRegfxTransform() {
    mApplied = mCanvas.getTransform();
}

bool RegfxCanvas::prepare() {
    if (!mHasSurface) {
        return false;
    }
    auto target = currentMatrix();
    if (!std::isfinite(target.a * target.d - target.b * target.c) || target.a * target.d - target.b * target.c == 0.f) {
        return false;
    }
    if (same(target, mApplied)) {
        return true;
    }
    auto inverse = mApplied;
    if (!inverse.invert()) {
        return false;
    }
    mCanvas.concat(inverse * target);
    mApplied = target;
    return true;
}

// ---- state ----

size_t RegfxCanvas::save() {
    size_t res = mStates.size();
    mStates.push_back({ mTransform, mBaseTransform, mOpacity, mStack.size() });
    return res;
}

bool RegfxCanvas::resetState() noexcept {
    const bool dirty = !mStates.empty() || mTransform != glm::mat4(1.f) || mBaseTransform != glm::mat4(1.f) ||
                       mOpacity != 1.f || !mStack.empty();
    unwindTo(0);
    mStates.clear();
    mTransform = glm::mat4(1.f);
    mBaseTransform = glm::mat4(1.f);
    mOpacity = 1.f;
    return dirty;
}

void RegfxCanvas::restore() {
    if (mStates.empty()) {
        return;
    }
    auto s = mStates.back();
    mStates.pop_back();
    mTransform = s.transform;
    mBaseTransform = s.baseTransform;
    mOpacity = s.opacity;
    unwindTo(s.stackSize);
}

void RegfxCanvas::restore(size_t targetStackSize) {
    while (mStates.size() > targetStackSize) {
        restore();
    }
}

void RegfxCanvas::unwindTo(size_t stackSize) {
    if (mStack.size() <= stackSize) {
        return;
    }
    while (mStack.size() > stackSize) {
        auto entry = std::move(mStack.back());
        mStack.pop_back();
        if (!mHasSurface) {
            continue;
        }
        if (entry.kind == Kind::MASK) {
            // apply the mask to the layer before it's composited
            auto saved = mCanvas.save();
            auto inverse = mCanvas.getTransform();
            if (inverse.invert()) {
                mCanvas.concat(inverse * entry.maskTransform);
                regfx::Paint p;
                p.color = regfx::RG_WHITE;
                p.blend_mode = regfx::BlendMode::DstIn;
                if (entry.mask && entry.mask->image()) {
                    mCanvas.drawImageRect(
                        entry.mask->image(), toRect({ entry.maskRect.x, entry.maskRect.y },
                                                    { entry.maskRect.z, entry.maskRect.w }),
                        regfx::SamplingOptions::Linear(), &p);
                }
            }
            mCanvas.restore(saved);
        }
        mCanvas.restore(entry.regfxPosition);
    }
    syncRegfxTransform();
}

void RegfxCanvas::popKind(Kind kind) {
    for (size_t i = mStack.size(); i > 0; --i) {
        if (mStack[i - 1].kind == kind) {
            unwindTo(i - 1);
            return;
        }
    }
    AUI_ASSERT_NO_CONDITION("unbalanced pop");
}

void RegfxCanvas::pushClipRect(const ARect<float>& rect, AClipOp op) {
    if (!mHasSurface) return;
    prepare();
    auto pos = mCanvas.save();
    mCanvas.clipRect(
        regfx::Rect { rect.p1.x, rect.p1.y, rect.p2.x, rect.p2.y },
        op == AClipOp::OP_INTERSECT ? regfx::ClipOp::Intersect : regfx::ClipOp::Difference);
    mStack.push_back({ Kind::CLIP, pos, nullptr, {}, {} });
}

void RegfxCanvas::pushClipRoundedRect(const ARect<float>& rect, float radius, AClipOp op) {
    if (!mHasSurface) return;
    prepare();
    auto pos = mCanvas.save();
    mCanvas.clipRoundedRect(
        regfx::RRect { regfx::Rect { rect.p1.x, rect.p1.y, rect.p2.x, rect.p2.y }, regfx::Rounding(radius) },
        op == AClipOp::OP_INTERSECT ? regfx::ClipOp::Intersect : regfx::ClipOp::Difference);
    mStack.push_back({ Kind::CLIP, pos, nullptr, {}, {} });
}

void RegfxCanvas::popClipRect() {
    popKind(Kind::CLIP);
}

void RegfxCanvas::pushMask(const _<ITexture>& maskTexture, const glm::vec4& maskRect) {
    if (!mHasSurface) return;
    prepare();
    regfx::LayerRec rec;
    rec.bounds = toRect({ maskRect.x, maskRect.y }, { maskRect.z, maskRect.w });
    auto pos = mCanvas.saveLayer(rec);
    // what is outside of the mask is invisible
    mCanvas.clipRect(*rec.bounds);
    mStack.push_back({ Kind::MASK, pos, std::dynamic_pointer_cast<RegfxTexture>(maskTexture), maskRect,
                       mCanvas.getTransform() });
}

void RegfxCanvas::popMask() {
    popKind(Kind::MASK);
}

void RegfxCanvas::pushLayer() {
    if (!mHasSurface) return;
    prepare();
    auto pos = mCanvas.saveLayer(regfx::LayerRec {});
    mStack.push_back({ Kind::LAYER, pos, nullptr, {}, {} });
}

void RegfxCanvas::popLayer() {
    popKind(Kind::LAYER);
}

void RegfxCanvas::clear(const AColor& color) {
    if (!mHasSurface) return;
    mCanvas.clearColor(toRegfx(color));
}

// ---- transform ----

void RegfxCanvas::setTransform(const glm::mat4& transform) {
    if (isSimple(transform)) {
        mTransform = mTransform * transform;
    } else {
        mBaseTransform = mBaseTransform * mTransform * transform;
        mTransform = glm::mat4(1.0f);
    }
}

void RegfxCanvas::setTransformForced(const glm::mat4& transform) noexcept {
    if (isSimple(transform)) {
        mBaseTransform = glm::mat4(1.0f);
        mTransform = transform;
    } else {
        mBaseTransform = transform;
        mTransform = glm::mat4(1.0f);
    }
}

void RegfxCanvas::translate(const glm::vec2& offset) {
    mTransform = glm::translate(mTransform, glm::vec3(offset, 0.f));
}

void RegfxCanvas::scale(const glm::vec2& multiplier) {
    mTransform = glm::scale(mTransform, glm::vec3(multiplier, 1.f));
}

void RegfxCanvas::rotate(const glm::vec3& axis, AAngleRadians angle) {
    mBaseTransform = mBaseTransform * mTransform * glm::rotate(glm::mat4(1.f), angle.radians(), axis);
    mTransform = glm::mat4(1.f);
}

void RegfxCanvas::rotate(AAngleRadians angle) {
    rotate({ 0.f, 0.f, 1.f }, angle);
}

// ---- shapes ----

void RegfxCanvas::drawTextured(
    const regfx::Paint& paintTemplate, const ATexturedBrush& brush, const AColor& tint, glm::vec2 position,
    glm::vec2 size, float radius) {
    auto texture = std::dynamic_pointer_cast<RegfxTexture>(brush.texture);
    if (!texture || !texture->image()) {
        return;
    }
    const auto& image = texture->image();
    const glm::vec2 texSize(image->width(), image->height());
    const glm::vec2 uv1 = brush.uv1.valueOr(glm::vec2(0.f));
    const glm::vec2 uv2 = brush.uv2.valueOr(glm::vec2(1.f));
    auto paint = paintTemplate;
    if (image->isAlphaOnly()) {
        paint.color = toRegfx(tint);
    } else if (tint != AColor::WHITE) {
        paint.color = regfx::RG_WHITE;
        paint.color_filter = regfx::ColorFilter::Blend(toRegfx(tint), regfx::BlendMode::Modulate);
    }
    auto sampling = brush.imageRendering == ImageRendering::SMOOTH ? regfx::SamplingOptions::Linear()
                                                                    : regfx::SamplingOptions::Nearest();
    auto dst = toRect(position, size);

    // render targets of an OpenGL device are stored bottom-up
    const bool flip = texture->renderTarget() && texture->isBottomUp();
    struct FlipScope {
        regfx::Canvas& canvas;
        bool active;
        uint32_t saved = 0;
        FlipScope(regfx::Canvas& canvas, bool active, glm::vec2 position, glm::vec2 size) : canvas(canvas), active(active) {
            if (active) {
                saved = canvas.save();
                canvas.translate(0.f, position.y * 2.f + size.y);
                canvas.scale(1.f, -1.f);
            }
        }
        ~FlipScope() {
            if (active) {
                canvas.restore(saved);
            }
        }
    } flipScope(mCanvas, flip, position, size);

    if (brush.repeat != Repeat::NONE) {
        // uv2 - uv1 > 1 repeats the texture
        glm::vec2 pixelsPerUnit = size / glm::max(uv2 - uv1, glm::vec2(1e-6f));
        glm::vec2 scale = pixelsPerUnit / texSize;
        regfx::Matrix2D local(scale.x, 0, 0, scale.y, position.x - uv1.x * pixelsPerUnit.x,
                              position.y - uv1.y * pixelsPerUnit.y);
        mCanvas.drawImageTiled(
            image, dst, ((brush.repeat & Repeat::X) != Repeat::NONE) ? regfx::TileMode::Repeat : regfx::TileMode::Clamp,
            ((brush.repeat & Repeat::Y) != Repeat::NONE) ? regfx::TileMode::Repeat : regfx::TileMode::Clamp, local, sampling, &paint);
        return;
    }

    regfx::Rect src { uv1.x * texSize.x, uv1.y * texSize.y, uv2.x * texSize.x, uv2.y * texSize.y };
    if (radius > 0.f) {
        mCanvas.drawImageRRect(image, src, regfx::RRect { dst, regfx::Rounding(radius) }, sampling, &paint);
    } else {
        mCanvas.drawImageRect(image, src, dst, sampling, &paint);
    }
}

void RegfxCanvas::fillShape(const APaint& paint, glm::vec2 position, glm::vec2 size, float radius) {
    if (!prepare()) {
        return;
    }
    const float maxRadius = std::min(size.x, size.y) * 0.5f;
    radius = std::clamp(radius, 0.f, maxRadius);

    AColor combined = paint.color;
    combined.a *= paint.opacity * mOpacity;

    regfx::Paint p;
    p.blend_mode = toBlendMode(paint.blending);

    auto draw = [&] {
        if (radius > 0.f) {
            mCanvas.drawRoundedRect(p, regfx::RRect { toRect(position, size), regfx::Rounding(radius) });
        } else {
            mCanvas.drawRect(p, toRect(position, size));
        }
    };

    std::visit(
        aui::lambda_overloaded {
          [&](const ASolidBrush& b) {
              p.color = toRegfx(b.solidColor * combined);
              draw();
          },
          [&](const ALinearGradientBrush& b) {
              if (b.colors.empty()) {
                  return;
              }
              // CSS-like: 0deg runs bottom to top, 90deg left to right
              const float angle = b.rotation.radians();
              const glm::vec2 dir(std::sin(angle), -std::cos(angle));
              const float length = std::abs(size.x * dir.x) + std::abs(size.y * dir.y);
              const glm::vec2 center = position + size * 0.5f;
              std::vector<regfx::Color> colors;
              std::vector<float> offsets;
              for (const auto& e : b.colors) {
                  colors.push_back(toRegfx(e.color * combined));
                  offsets.push_back(float(e.position));
              }
              regfx::Gradient g;
              g.start = { center.x - dir.x * length * 0.5f, center.y - dir.y * length * 0.5f };
              g.end = { center.x + dir.x * length * 0.5f, center.y + dir.y * length * 0.5f };
              if (colors.size() == 1) {
                  colors.push_back(colors.front());
                  offsets = { 0.f, 1.f };
              }
              g.stop_colors = colors;
              g.stop_offsets = offsets;
              p.color = regfx::RG_WHITE;
              p.color_source.fill = g;
              draw();
          },
          [&](const ATexturedBrush& b) {
              combined.a = combined.a;
              drawTextured(p, b, combined, position, size, radius);
          },
          [&](const ACustomShaderBrush&) { warnOnce("ACustomShaderBrush is not supported by the regfx renderer"); },
        },
        paint.brush);
}

void RegfxCanvas::rectangle(const APaint& paint, glm::vec2 position, glm::vec2 size) {
    fillShape(paint, position, size, 0.f);
}

void RegfxCanvas::roundedRectangle(const APaint& paint, glm::vec2 position, glm::vec2 size, float radius) {
    fillShape(paint, position, size, radius);
}

void RegfxCanvas::rectangleBorder(const APaint& paint, glm::vec2 position, glm::vec2 size, float lineWidth) {
    roundedRectangleBorder(paint, position, size, 0.f, lineWidth);
}

void RegfxCanvas::roundedRectangleBorder(
    const APaint& paint, glm::vec2 position, glm::vec2 size, float radius, int borderWidth) {
    if (!prepare() || borderWidth <= 0) {
        return;
    }
    auto color = solidColor(paint);
    color.a *= mOpacity;
    regfx::Paint p;
    p.color = toRegfx(color);
    p.blend_mode = toBlendMode(paint.blending);
    p.style = regfx::PaintStyle::Stroke;
    p.stroke.width = float(borderWidth);
    // The border is inside of the rect. regfx strokes rects and rounded rects inwards from their outline (checked
    // against ARender pixel by pixel), so the outline of the rect itself is the path.
    const auto outer = toRect(position, size);
    if (size.x <= float(borderWidth) * 2.f || size.y <= float(borderWidth) * 2.f) {
        p.style = regfx::PaintStyle::Fill;
        mCanvas.drawRect(p, outer);
        return;
    }
    if (radius > 0.f) {
        mCanvas.drawRoundedRect(p, regfx::RRect { outer, regfx::Rounding(radius) });
    } else {
        mCanvas.drawRect(p, outer);
    }
}

void RegfxCanvas::boxShadow(
    const APaint& paint, glm::vec2 position, glm::vec2 size, float blurRadius, const AColor& color) {
    if (!prepare()) {
        return;
    }
    regfx::BoxShadow shadow;
    shadow.blur_radius = blurRadius;
    shadow.color = toRegfx(color, mOpacity * paint.opacity);
    shadow.clip_to_box = false;
    mCanvas.drawBoxShadow(regfx::RRect { toRect(position, size), regfx::Rounding(0.f) }, shadow);
}

void RegfxCanvas::boxShadowInner(
    const APaint& paint, glm::vec2 position, glm::vec2 size, float blurRadius, float spreadRadius,
    float borderRadius, const AColor& color, glm::vec2 offset) {
    if (!prepare()) {
        return;
    }
    regfx::BoxShadow shadow;
    shadow.offset = { offset.x, offset.y };
    shadow.blur_radius = blurRadius;
    shadow.spread = spreadRadius;
    shadow.color = toRegfx(color, mOpacity * paint.opacity);
    shadow.inset = true;
    mCanvas.drawBoxShadow(regfx::RRect { toRect(position, size), regfx::Rounding(borderRadius) }, shadow);
}

// ---- text ----

_<aui::IMultiStringCanvas> RegfxCanvas::newMultiStringCanvas(const AFontStyle& style) {
    return mBackend.newMultiStringCanvas(style);
}

_<aui::IPrerenderedString> RegfxCanvas::prerenderString(glm::vec2 position, const AString& text, const AFontStyle& fs) {
    return mBackend.prerenderString(position, text, fs);
}

void RegfxCanvas::string(const APaint& paint, glm::vec2 position, const AString& string, const AFontStyle& fs) {
    if (string.empty()) return;
    auto c = newMultiStringCanvas(fs);
    c->addString(position, string);
    c->finalize()->draw(*this);
}

void RegfxCanvas::prerenderedString(
    const APaint& paint, glm::vec2 position, const _<aui::IPrerenderedString>& prerenderedString) {
    if (prerenderedString) {
        prerenderedString->draw(*this);
    }
}

void RegfxCanvas::glyphRect(
    const _<ITexture>& texture, glm::vec2 position, glm::vec2 size, glm::vec2 u1, glm::vec2 u2, const AColor& color,
    bool isSubpixel) {
    auto tex = std::dynamic_pointer_cast<RegfxTexture>(texture);
    if (!tex || !tex->image() || !prepare()) {
        return;
    }
    const auto& image = tex->image();
    regfx::Paint p;
    p.color = toRegfx(color, mOpacity);
    const glm::vec2 texSize(image->width(), image->height());
    mCanvas.drawImageRect(
        image, regfx::Rect { u1.x * texSize.x, u1.y * texSize.y, u2.x * texSize.x, u2.y * texSize.y },
        toRect(position, size),
        tex->filter() == TextureFilter::NEAREST ? regfx::SamplingOptions::Nearest() : regfx::SamplingOptions::Linear(),
        &p, regfx::SrcRectConstraint::Fast);
}

// ---- lines ----

namespace {
void setupStroke(regfx::Paint& p, const ABorderStyle& style, float widthPx) {
    p.style = regfx::PaintStyle::Stroke;
    p.stroke.width = widthPx;
    std::visit(
        aui::lambda_overloaded {
          [](const ABorderStyle::Solid&) {},
          [&](const ABorderStyle::Dashed& d) {
              const float dash = d.dashWidth.valueOr(1.f) * widthPx;
              const float space = d.spaceBetweenDashes.valueOr(2.f) * widthPx;
              p.stroke.dash = regfx::Dash(dash, space);
          },
        },
        style.value());
}
}   // namespace

void RegfxCanvas::lines(const APaint& paint, AArrayView<glm::vec2> points, const ABorderStyle& style, AMetric width) {
    if (points.size() < 2 || !prepare()) {
        return;
    }
    regfx::Path path;
    path.moveTo(points[0].x, points[0].y);
    for (size_t i = 1; i < points.size(); ++i) {
        path.lineTo(points[i].x, points[i].y);
    }
    regfx::Paint p;
    auto color = solidColor(paint);
    color.a *= mOpacity;
    p.color = toRegfx(color);
    p.blend_mode = toBlendMode(paint.blending);
    setupStroke(p, style, width.getValuePx());
    mCanvas.drawPath(p, path);
}

void RegfxCanvas::lines(
    const APaint& paint, AArrayView<std::pair<glm::vec2, glm::vec2>> points, const ABorderStyle& style,
    AMetric width) {
    if (points.size() == 0 || !prepare()) {
        return;
    }
    regfx::Path path;
    for (const auto& [a, b] : points) {
        path.moveTo(a.x, a.y);
        path.lineTo(b.x, b.y);
    }
    regfx::Paint p;
    auto color = solidColor(paint);
    color.a *= mOpacity;
    p.color = toRegfx(color);
    p.blend_mode = toBlendMode(paint.blending);
    setupStroke(p, style, width.getValuePx());
    mCanvas.drawPath(p, path);
}

void RegfxCanvas::points(const APaint& paint, AArrayView<glm::vec2> points, AMetric size) {
    if (points.size() == 0 || !prepare()) {
        return;
    }
    regfx::Paint p;
    auto color = solidColor(paint);
    color.a *= mOpacity;
    p.color = toRegfx(color);
    p.blend_mode = toBlendMode(paint.blending);
    const float s = size.getValuePx();
    for (const auto& point : points) {
        mCanvas.drawRect(p, toRect(point - glm::vec2(s * 0.5f), glm::vec2(s)));
    }
}

void RegfxCanvas::squareSector(
    const APaint& paint, const glm::vec2& position, const glm::vec2& size, AAngleRadians begin, AAngleRadians end) {
    if (!prepare()) {
        return;
    }
    constexpr float TWO_PI = 6.28318530718f;
    regfx::Paint p;
    auto color = solidColor(paint);
    color.a *= mOpacity;
    p.color = toRegfx(color);
    p.blend_mode = toBlendMode(paint.blending);

    float sweep = end.radians() - begin.radians();
    if (sweep >= TWO_PI - 0.0001f) {
        mCanvas.drawRect(p, toRect(position, size));
        return;
    }
    sweep = std::fmod(sweep, TWO_PI);
    if (sweep < 0.f) sweep += TWO_PI;

    // a fan from the center, longer than the square; the square clips it. 0 is up, clockwise
    const glm::vec2 center = position + size * 0.5f;
    const float R = glm::length(size);
    const int steps = std::max(2, int(std::ceil(sweep / 0.1f)));
    regfx::Path path;
    path.moveTo(center.x, center.y);
    for (int i = 0; i <= steps; ++i) {
        const float a = begin.radians() + sweep * float(i) / float(steps);
        path.lineTo(center.x + std::sin(a) * R, center.y - std::cos(a) * R);
    }
    path.close();
    auto saved = mCanvas.save();
    mCanvas.clipRect(toRect(position, size));
    mCanvas.drawPath(p, path);
    mCanvas.restore(saved);
}

void RegfxCanvas::backdrops(glm::ivec2 position, glm::ivec2 size, std::span<const ass::Backdrop::Any> backdrops) {
    if (!prepare()) {
        return;
    }
    regfx::Arc<regfx::ImageFilter> filter;
    for (const auto& effect : backdrops) {
        std::visit(
            aui::lambda_overloaded {
              [&](const ass::Backdrop::GaussianBlur& b) {
                  auto custom = b.findOptimalParams();
                  const float sigma = custom.radius.getValuePx() * float(custom.downscale) * 0.5f;
                  filter = regfx::ImageFilter::Blur(sigma, sigma, regfx::TileMode::Mirror, filter);
              },
              [&](const ass::Backdrop::GaussianBlurCustom& b) {
                  const float sigma = b.radius.getValuePx() * float(b.downscale) * 0.5f;
                  filter = regfx::ImageFilter::Blur(sigma, sigma, regfx::TileMode::Mirror, filter);
              },
              [&](const ass::Backdrop::LiquidFluid&) {
                  warnOnce("Backdrop::LiquidFluid is not supported by the regfx renderer");
              },
            },
            effect);
    }
    if (!filter) {
        return;
    }
    regfx::LayerRec rec;
    rec.bounds = toRect(position, size);
    rec.backdrop = filter;
    auto pos = mCanvas.saveLayer(rec);
    mCanvas.restore(pos);
    syncRegfxTransform();
}

void RegfxCanvas::enqueueGlCallback(std::function<void(const glm::mat4& transform)> callback) {
    warnOnce("enqueueGlCallback was used, but the regfx renderer has no OpenGL context to run it with; skipped");
}
