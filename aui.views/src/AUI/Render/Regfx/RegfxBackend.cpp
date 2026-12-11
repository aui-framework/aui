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


#include "RegfxBackend.h"

#include "RegfxText.h"
#include <tuple>
#include <AUI/Logging/ALogger.h>
#include <glm/gtc/matrix_transform.hpp>

static constexpr auto LOG_TAG = "RegfxBackend";

class RegfxBackend::OffscreenPass : public IOffscreenRenderPass {
public:
    OffscreenPass(RegfxBackend& backend, _<RegfxTexture> target)
      : target(std::move(target)), canvas(backend, backend.runtime()), renderer(canvas, backend), backend(backend) {
        this->target->makeRenderTarget();
        canvas.begin(this->target->renderTarget());
        if (backend.mOffscreenGlCallbackRunner) {
            canvas.setGlCallbackRunner([this](const auto& callback, const glm::mat4& transform, auto clipBox) {
                // the runner of the frame this pass belongs to; still set, since the pass is recorded within the frame
                if (this->backend.mOffscreenGlCallbackRunner) {
                    this->backend.mOffscreenGlCallbackRunner(canvas, *this->target, callback, transform, clipBox);
                }
            });
        }
    }

    ARenderContext context() override {
        return {
            .canvas = canvas,
            .backend = backend,
            .render = renderer,
            .clipRect = ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, target->getSize()),
        };
    }

    _<RegfxTexture> target;
    RegfxCanvas canvas;
    AUIRenderer renderer;
    RegfxBackend& backend;
};

RegfxBackend::RegfxBackend(_<RegfxRuntime> runtime)
  : mRuntime(std::move(runtime)) {}

RegfxBackend::~RegfxBackend() = default;

_<ITexture> RegfxBackend::createTexture(glm::u32vec2 size, APixelFormat format, TextureFilter filter) {
    return _new<RegfxTexture>(mRuntime, size, format, filter);
}

_<IRenderer::IMultiStringCanvas> RegfxBackend::newMultiStringCanvas(const AFontStyle& style) {
    return newRegfxMultiStringCanvas(mRuntime, style);
}

_<IRenderer::IPrerenderedString> RegfxBackend::prerenderString(
    glm::vec2 position, const AString& text, const AFontStyle& fs) {
    if (text.empty()) return nullptr;
    auto c = newMultiStringCanvas(fs);
    c->addString(position, text);
    return c->finalize();
}

AImage RegfxBackend::readback(const _<ITexture>& texture) {
    if (auto t = std::dynamic_pointer_cast<RegfxTexture>(texture)) {
        encodeOffscreenAndSubmit();
        return t->readback();
    }
    return {};
}

AImage RegfxBackend::textureImage(const _<ITexture>& texture) {
    if (auto t = std::dynamic_pointer_cast<RegfxTexture>(texture); t && t->uploaded()) {
        return *t->uploaded();
    }
    return readback(texture);
}

void RegfxBackend::encodeOffscreenAndSubmit() {
    if (mPending.empty()) {
        return;
    }
    auto cmd = mRuntime->device().createCommandBuffer();
    cmd->begin();
    encodeOffscreen(*cmd);
    cmd->end();
    mRuntime->submit(*cmd);
    mRuntime->endFrame();
}

_unique<IOffscreenRenderPass> RegfxBackend::beginOffscreen(const _<ITexture>& renderTarget) {
    auto target = std::dynamic_pointer_cast<RegfxTexture>(renderTarget);
    if (!target) {
        throw AException("RegfxBackend::beginOffscreen: not a regfx texture");
    }
    return std::make_unique<OffscreenPass>(*this, std::move(target));
}

void RegfxBackend::endOffscreen(_unique<IOffscreenRenderPass> pass) {
    auto* p = dynamic_cast<OffscreenPass*>(pass.get());
    if (!p) {
        return;
    }
    std::ignore = pass.release();   // owned by mPending now
    mPending.emplace_back(p);
}

_<ITexture> RegfxBackend::createRoundedRectMask(
    const ARect<float>& rect, float radius, bool inverted, const ARect<float>& bounds, const glm::mat4& transform) {
    const glm::u32vec2 size(
        std::max(1u, unsigned(std::ceil(bounds.size().x))), std::max(1u, unsigned(std::ceil(bounds.size().y))));
    auto texture = createTexture(size, APixelFormat::R8_UNORM, TextureFilter::NEAREST);
    auto pass = beginOffscreen(texture);
    auto ctx = pass->context();
    ctx.canvas.clear(inverted ? AColor::WHITE : AColor::TRANSPARENT_BLACK);
    // an inverted mask is the whole bounds without the shape
    APaint paint { ASolidBrush { AColor::WHITE } };
    if (inverted) {
        paint.blending = Blending::CLEAR;
    }
    ctx.canvas.setTransform(
        glm::translate(ctx.canvas.getTransform(), glm::vec3(-bounds.min(), 0.f)) * transform);
    ctx.canvas.roundedRectangle(paint, rect.min(), rect.size(), radius);
    endOffscreen(std::move(pass));
    return texture;
}

_<ITexture> RegfxBackend::createRectMask(
    const ARect<float>& rect, bool inverted, const ARect<float>& bounds, const glm::mat4& transform) {
    return createRoundedRectMask(rect, 0.f, inverted, bounds, transform);
}

IRendererBackend::AMergedMask RegfxBackend::mergeMasks(
    const _<ITexture>& mask1, const glm::vec4& mask1Rect, const _<ITexture>& mask2, const glm::vec4& mask2Rect) {
    const float x = std::max(mask1Rect.x, mask2Rect.x);
    const float y = std::max(mask1Rect.y, mask2Rect.y);
    const float w = std::min(mask1Rect.x + mask1Rect.z, mask2Rect.x + mask2Rect.z) - x;
    const float h = std::min(mask1Rect.y + mask1Rect.w, mask2Rect.y + mask2Rect.w) - y;
    auto m1 = std::dynamic_pointer_cast<RegfxTexture>(mask1);
    auto m2 = std::dynamic_pointer_cast<RegfxTexture>(mask2);
    if (w <= 0.f || h <= 0.f || !m1 || !m2) {
        return { nullptr, glm::vec4(0.f) };
    }
    const glm::u32vec2 size(std::max(1u, unsigned(std::ceil(w))), std::max(1u, unsigned(std::ceil(h))));
    auto texture = createTexture(size, APixelFormat::R8_UNORM, TextureFilter::NEAREST);
    auto pass = beginOffscreen(texture);
    auto& pc = dynamic_cast<OffscreenPass&>(*pass);
    pc.canvas.clear(AColor::TRANSPARENT_BLACK);
    // the first mask as is, then multiplied by the second
    pc.canvas.rectangle(
        APaint { ATexturedBrush { .texture = m1, .imageRendering = ImageRendering::SMOOTH } },
        { mask1Rect.x - x, mask1Rect.y - y }, { mask1Rect.z, mask1Rect.w });
    pc.canvas.intersectWithMask(m2, { mask2Rect.x - x, mask2Rect.y - y }, { mask2Rect.z, mask2Rect.w });
    endOffscreen(std::move(pass));
    return { texture, glm::vec4(x, y, float(size.x), float(size.y)) };
}

void RegfxBackend::encodeOffscreen(regfx::CommandBuffer& commandBuffer) {
    for (auto& pass : mPending) {
        pass->canvas.encode(commandBuffer);
    }
    mPending.clear();
}
