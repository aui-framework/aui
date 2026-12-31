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

#include "CanvasTrace.h"
#include "Format.h"

#include <map>
#include <glm/gtc/matrix_transform.hpp>

#include <AUI/IO/AFileOutputStream.h>
#include <AUI/Image/png/PngImageLoader.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Render/ACanvas.hpp>
#include <AUI/Render/ACanvasRecording.h>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ITexture.h>
#include <AUI/Thread/AThread.h>

static const ALogCategory LOG_TAG { "canvastrace" };

namespace aui::canvastrace {
namespace {

/// R8 or RGBA8 to a png of 4 channels; a png keeps both exactly
void savePng(const APath& path, const AImage& image) {
    const glm::uvec2 size = image.size();
    AImage rgba(size, APixelFormat::R8G8B8A8_UNORM);
    for (unsigned y = 0; y < size.y; ++y) {
        for (unsigned x = 0; x < size.x; ++x) {
            if (image.format() == APixelFormat::R8_UNORM) {
                const auto value = uint8_t(image.buffer().data()[size_t(y) * image.stride() + x]);
                rgba.set({ x, y }, AColor(1.f, 1.f, 1.f, float(value) / 255.f));
            } else {
                rgba.set({ x, y }, image.get({ x, y }));
            }
        }
    }
    AFileOutputStream stream(path);
    PngImageLoader::save(stream, rgba);
}

/**
 * Records every call. Nothing is drawn: the canvas of the window is only asked to prepare strings.
 */
class RecordingCanvas final : public ACanvas, public aui::ICanvasRecorder {
public:
    explicit RecordingCanvas(ACanvas& real) : mReal(real) {}

    AJson::Array commands;
    std::vector<_<ITexture>> textures;
    std::vector<_<AFont>> fonts;
    unsigned unsupported = 0;

    // state -------------------------------------------------------------------------------------------------------

    size_t save() override {
        const auto result = mStates.size();
        mStates.push_back({ mTransform, mBaseTransform, mOpacity });
        add("save");
        return result;
    }

    bool resetState() noexcept override {
        const bool dirty = !mStates.empty();
        mStates.clear();
        mTransform = mBaseTransform = glm::mat4(1.f);
        mOpacity = 1.f;
        return dirty;
    }

    void restore() override {
        if (mStates.empty()) {
            return;
        }
        pop();
        add("restore");
    }

    void restore(size_t targetStackSize) override {
        if (mStates.size() <= targetStackSize) {
            return;
        }
        while (mStates.size() > targetStackSize) {
            pop();
        }
        add("restoreTo", AJson(int(targetStackSize)));
    }

    void setTransform(const glm::mat4& transform) override {
        add("setTransform", format::matrix(transform));
        if (isSimple(transform)) {
            mTransform = mTransform * transform;
        } else {
            mBaseTransform = mBaseTransform * mTransform * transform;
            mTransform = glm::mat4(1.f);
        }
    }

    const glm::mat4 getTransform() const noexcept override { return mBaseTransform * mTransform; }

    void setTransformForced(const glm::mat4& transform) noexcept override {
        add("setTransformForced", format::matrix(transform));
        mBaseTransform = isSimple(transform) ? glm::mat4(1.f) : transform;
        mTransform = isSimple(transform) ? transform : glm::mat4(1.f);
    }

    void translate(const glm::vec2& offset) override {
        add("translate", format::vec(offset));
        mTransform = glm::translate(mTransform, glm::vec3(offset, 0.f));
    }

    void scale(const glm::vec2& multiplier) override {
        add("scale", format::vec(multiplier));
        mTransform = glm::scale(mTransform, glm::vec3(multiplier, 1.f));
    }

    void rotate(const glm::vec3& axis, AAngleRadians angle) override {
        add("rotate", AJson(format::floats({ axis.x, axis.y, axis.z })), AJson(double(angle.radians())));
        mBaseTransform = mBaseTransform * mTransform * glm::rotate(glm::mat4(1.f), angle.radians(), axis);
        mTransform = glm::mat4(1.f);
    }

    void rotate(AAngleRadians angle) override { rotate({ 0.f, 0.f, 1.f }, angle); }

    const glm::mat4& getBaseTransform() const noexcept override { return mBaseTransform; }

    void setBaseTransform(const glm::mat4& transform) noexcept override {
        add("setBaseTransform", format::matrix(transform));
        mBaseTransform = transform;
    }

    float getOpacity() const noexcept override { return mOpacity; }

    void setOpacity(float opacity) noexcept override {
        add("opacity", AJson(double(opacity)));
        mOpacity = opacity;
    }

    // clips, masks, layers ----------------------------------------------------------------------------------------

    void pushClipRect(const ARect<float>& rect, AClipOp op) override {
        add("pushClipRect", this->rect(rect), AJson(int(op)));
    }

    void pushClipRoundedRect(const ARect<float>& rect, float radius, AClipOp op) override {
        add("pushClipRoundedRect", this->rect(rect), AJson(double(radius)), AJson(int(op)));
    }

    void popClipRect() override { add("popClipRect"); }

    void pushMask(const _<ITexture>& maskTexture, const glm::vec4& maskRect) override {
        add("pushMask", AJson(texture(maskTexture)),
            AJson(format::floats({ maskRect.x, maskRect.y, maskRect.z, maskRect.w })));
    }

    void popMask() override { add("popMask"); }
    void pushLayer() override { add("pushLayer"); }
    void popLayer() override { add("popLayer"); }
    void clear(const AColor& color) override { add("clear", format::color(color)); }

    // drawing -----------------------------------------------------------------------------------------------------

    void rectangle(const APaint& paint, glm::vec2 position, glm::vec2 size) override {
        add("rectangle", this->paint(paint), format::vec(position), format::vec(size));
    }

    void roundedRectangle(const APaint& paint, glm::vec2 position, glm::vec2 size, float radius) override {
        add("roundedRectangle", this->paint(paint), format::vec(position), format::vec(size), AJson(double(radius)));
    }

    void rectangleBorder(const APaint& paint, glm::vec2 position, glm::vec2 size, float lineWidth) override {
        add("rectangleBorder", this->paint(paint), format::vec(position), format::vec(size), AJson(double(lineWidth)));
    }

    void roundedRectangleBorder(
        const APaint& paint, glm::vec2 position, glm::vec2 size, float radius, int borderWidth) override {
        add("roundedRectangleBorder", this->paint(paint), format::vec(position), format::vec(size),
            AJson(double(radius)), AJson(borderWidth));
    }

    void boxShadow(const APaint& paint, glm::vec2 position, glm::vec2 size, float blurRadius,
                   const AColor& color) override {
        add("boxShadow", this->paint(paint), format::vec(position), format::vec(size), AJson(double(blurRadius)),
            format::color(color));
    }

    void boxShadowInner(const APaint& paint, glm::vec2 position, glm::vec2 size, float blurRadius, float spreadRadius,
                        float borderRadius, const AColor& color, glm::vec2 offset) override {
        add("boxShadowInner", this->paint(paint), format::vec(position), format::vec(size),
            AJson(double(blurRadius)), AJson(double(spreadRadius)), AJson(double(borderRadius)), format::color(color),
            format::vec(offset));
    }

    void squareSector(const APaint& paint, const glm::vec2& position, const glm::vec2& size, AAngleRadians begin,
                      AAngleRadians end) override {
        add("squareSector", this->paint(paint), format::vec(position), format::vec(size),
            AJson(double(begin.radians())), AJson(double(end.radians())));
    }

    void lines(const APaint& paint, AArrayView<glm::vec2> points, const ABorderStyle& style, AMetric width) override {
        add("lines", this->paint(paint), pointList(points), borderStyle(style), AJson(double(width.getValuePx())));
    }

    void lines(const APaint& paint, AArrayView<std::pair<glm::vec2, glm::vec2>> points, const ABorderStyle& style,
               AMetric width) override {
        AJson::Array list;
        for (const auto& [a, b] : points) {
            list << format::vec(a) << format::vec(b);
        }
        add("linePairs", this->paint(paint), AJson(std::move(list)), borderStyle(style),
            AJson(double(width.getValuePx())));
    }

    void points(const APaint& paint, AArrayView<glm::vec2> points, AMetric size) override {
        add("points", this->paint(paint), pointList(points), AJson(double(size.getValuePx())));
    }

    void backdrops(glm::ivec2 position, glm::ivec2 size, std::span<const ass::Backdrop::Any> backdrops) override {
        AJson::Array list;
        for (const auto& effect : backdrops) {
            std::visit(
                aui::lambda_overloaded {
                  [&](const ass::Backdrop::GaussianBlur& v) {
                      list << AJson(AJson::Array { "blur", AJson(double(v.radius.getValuePx())) });
                  },
                  [&](const ass::Backdrop::GaussianBlurCustom& v) {
                      list << AJson(AJson::Array { "blurCustom", AJson(double(v.radius.getValuePx())),
                                                   AJson(v.downscale) });
                  },
                  [&](const ass::Backdrop::LiquidFluid&) { list << AJson(AJson::Array { "liquidFluid" }); },
                },
                effect);
        }
        add("backdrops", format::vec(position), format::vec(size), AJson(std::move(list)));
    }

    void enqueueGlCallback(std::function<void(const glm::mat4&)>) override {
        ++unsupported;
        add("unsupported", "enqueueGlCallback");
    }

    // text --------------------------------------------------------------------------------------------------------

    void string(const APaint& paint, glm::vec2 position, const AString& string, const AFontStyle& fs) override {
        add("string", this->paint(paint), format::vec(position), AJson(string), fontStyle(fs));
    }

    void prerenderedString(const APaint&, glm::vec2, const _<aui::IPrerenderedString>& string) override {
        if (!string) {
            return;
        }
        if (!string->source()) {
            ++unsupported;   // made before enable(): its draw() may still tell something, i.e., glyphs of ARender
        }
        string->draw(*this);
    }

    void prerenderedText(const aui::TextSource& source) override {
        AJson::Array runs;
        for (const auto& run : source.runs) {
            runs << AJson(AJson::Array { format::vec(run.position), AJson(AString(std::u32string_view(run.text))) });
        }
        add("text", fontStyle(source.style), AJson(std::move(runs)));
    }

    void glyphRect(const _<ITexture>& texture, glm::vec2 position, glm::vec2 size, glm::vec2 u1, glm::vec2 u2,
                   const AColor& color, bool isSubpixel) override {
        add("glyphRect", AJson(this->texture(texture)), format::vec(position), format::vec(size), format::vec(u1),
            format::vec(u2), format::color(color), AJson(isSubpixel));
    }

    _<aui::IMultiStringCanvas> newMultiStringCanvas(const AFontStyle& style) override {
        return mReal.newMultiStringCanvas(style);
    }

    _<aui::IPrerenderedString> prerenderString(glm::vec2 position, const AString& text,
                                               const AFontStyle& fs) override {
        return mReal.prerenderString(position, text, fs);
    }

private:
    struct State {
        glm::mat4 transform;
        glm::mat4 baseTransform;
        float opacity;
    };

    ACanvas& mReal;
    std::vector<State> mStates;
    glm::mat4 mTransform { 1.f };
    glm::mat4 mBaseTransform { 1.f };
    float mOpacity = 1.f;

    void pop() {
        mTransform = mStates.back().transform;
        mBaseTransform = mStates.back().baseTransform;
        mOpacity = mStates.back().opacity;
        mStates.pop_back();
    }

    template <typename... Args>
    void add(const char* name, Args&&... args) {
        commands << AJson(AJson::Array { AJson(name), AJson(std::forward<Args>(args))... });
    }

    static AJson rect(const ARect<float>& r) { return AJson(format::floats({ r.p1.x, r.p1.y, r.p2.x, r.p2.y })); }

    static AJson pointList(AArrayView<glm::vec2> points) {
        AJson::Array list;
        for (const auto& p : points) {
            list << format::vec(p);
        }
        return AJson(std::move(list));
    }

    static AJson borderStyle(const ABorderStyle& style) {
        const auto dashed = std::get_if<ABorderStyle::Dashed>(&style.value());
        if (!dashed) {
            return AJson("solid");
        }
        const auto optional = [](const AOptional<float>& v) { return v ? AJson(double(*v)) : AJson(nullptr); };
        return AJson(AJson::Array { optional(dashed->dashWidth), optional(dashed->spaceBetweenDashes) });
    }

    int texture(const _<ITexture>& texture) {
        if (!texture) {
            return -1;
        }
        for (size_t i = 0; i < textures.size(); ++i) {
            if (textures[i] == texture) {
                return int(i);
            }
        }
        textures.push_back(texture);
        return int(textures.size() - 1);
    }

    AJson paint(const APaint& paint) {
        AJson brush = std::visit(
            aui::lambda_overloaded {
              [](const ASolidBrush& b) { return AJson(AJson::Array { "solid", format::color(b.solidColor) }); },
              [](const ALinearGradientBrush& b) {
                  AJson::Array colors;
                  for (const auto& entry : b.colors) {
                      colors << AJson(
                          AJson::Array { AJson(double(float(entry.position))), format::color(entry.color) });
                  }
                  return AJson(AJson::Array { "gradient", AJson(std::move(colors)),
                                              AJson(double(b.rotation.radians())) });
              },
              [this](const ATexturedBrush& b) {
                  const auto uv = [](const AOptional<glm::vec2>& v) { return v ? format::vec(*v) : AJson(nullptr); };
                  return AJson(AJson::Array { "texture", AJson(texture(b.texture)), uv(b.uv1), uv(b.uv2),
                                              AJson(int(b.imageRendering)), AJson(int(b.repeat)),
                                              AJson(b.premultiplied) });
              },
              [this](const ACustomShaderBrush&) {
                  ++unsupported;
                  return AJson(AJson::Array { "customShader" });
              },
            },
            paint.brush);
        return AJson(AJson::Array { std::move(brush), format::color(paint.color), AJson(int(paint.blending)),
                                    AJson(double(paint.opacity)) });
    }

    AJson fontStyle(const AFontStyle& style) {
        int font = -1;
        if (style.font) {
            auto it = std::find(fonts.begin(), fonts.end(), style.font);
            font = int(it - fonts.begin());
            if (it == fonts.end()) {
                fonts.push_back(style.font);
            }
        }
        return AJson(AJson::Array { AJson(font), AJson(int(style.size)), AJson(int(style.fontRendering)),
                                    format::color(style.color), AJson(style.lineThrough), AJson(style.overline),
                                    AJson(style.underline), AJson(style.italic), AJson(style.bold),
                                    AJson(int(style.align)), AJson(style.lineSpacing) });
    }
};

void write(const APath& directory, RecordingCanvas& canvas, IRendererBackend& backend, glm::uvec2 size,
           const AString& renderer) {
    (directory / "textures").makeDirs();
    (directory / "fonts").makeDirs();

    AJson::Array textures;
    for (size_t i = 0; i < canvas.textures.size(); ++i) {
        const auto image = backend.textureImage(canvas.textures[i]);
        if (image.width() == 0 || image.height() == 0) {
            aui::logger().warn(LOG_TAG) << "texture " << i << " has no pixels to save";
            ++canvas.unsupported;
            textures << AJson(nullptr);
            continue;
        }
        const auto file = "textures/{}.png"_format(i);
        savePng(directory / file, image);
        textures << AJson(AJson::Object {
          { "file", AJson(file) },
          { "alphaOnly", AJson(image.format() == APixelFormat::R8_UNORM) },
        });
    }

    AJson::Array fonts;
    for (size_t i = 0; i < canvas.fonts.size(); ++i) {
        const auto file = "fonts/{}"_format(i);
        const auto data = canvas.fonts[i]->readData();
        AFileOutputStream(directory / file).write(data.data(), data.getSize());
        fonts << AJson(AJson::Object {
          { "file", AJson(file) },
          { "family", AJson(canvas.fonts[i]->getFontFamilyName()) },
        });
    }

    // one command per line: easy to read, grep and diff
    AString commands;
    for (const auto& command : canvas.commands) {
        commands += (commands.empty() ? "\n    " : ",\n    ");
        commands += AJson::toString(command);
    }
    const auto json = "{{\n  \"version\": {},\n  \"size\": [{}, {}],\n  \"renderer\": {},\n  \"unsupported\": {},\n"
                      "  \"textures\": {},\n  \"fonts\": {},\n  \"commands\": [{}\n  ]\n}}\n"_format(
                          format::VERSION, size.x, size.y, AJson::toString(AJson(renderer)), canvas.unsupported,
                          AJson::toString(AJson(std::move(textures))), AJson::toString(AJson(std::move(fonts))),
                          commands);
    const auto utf8 = json.toStdString();
    AFileOutputStream(directory / "frame.json").write(utf8.data(), utf8.size());
}

/// captures waiting for their frame; destroying one disconnects it
std::vector<_<AObject>> gPending;

void captureNow(AWindow& window, const APath& directory) {
    auto& context = *window.getRenderingContext();
    RecordingCanvas canvas(context.canvas());
    const auto size = glm::uvec2(window.getSize());
    const auto saved = canvas.save();
    canvas.clear(AColor::TRANSPARENT_BLACK);
    window.render(ARenderContext {
      .canvas = canvas,
      .backend = context.backend(),
      .render = context.renderer(),
      .clipRect = ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, size),
    });
    canvas.restore(saved);
    write(directory, canvas, context.backend(), size, context.rendererName());
}

}   // namespace

void enable() { aui::setCanvasRecordingEnabled(true); }

AFuture<APath> captureFrame(AWindow& window, APath directory) {
    if (!aui::isCanvasRecordingEnabled()) {
        throw AException("canvas capture is not enabled: ARemoteDebug::start or aui::canvastrace::enable");
    }
    if (!window.getRenderingContext()) {
        throw AException("the window has no rendering context");
    }
    if (directory.empty()) {
        directory = APath::workingDir() /
                    "{}.canvastrace"_format(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                std::chrono::system_clock::now().time_since_epoch())
                                                .count());
    }
    directory.makeDirs();

    return AFuture<APath>::create([&](AFuture<APath>::Resolver resolver) {
        auto capture = _new<AObject>();
        gPending.push_back(capture);
        // postRender is inside of the frame: the graphics context is there, and the views have drawn what they cache
        AObject::connect(window.postRender, *capture, [&window, capture = capture.get(), directory, resolver,
                                                       done = false]() mutable {
            if (std::exchange(done, true)) {
                return;
            }
            std::exception_ptr failure;
            try {
                captureNow(window, directory);
            } catch (const AException& e) {
                aui::logger().err(LOG_TAG) << "capture failed: " << e;
                failure = std::current_exception();
            }
            // the screenshot is taken between frames; the slot goes away with its object
            AThread::current()->enqueue([capture, directory, resolver, failure,
                                         alive = aui::ptr::shared_from_this(&window), &window] {
                std::erase_if(gPending, [capture](const _<AObject>& i) { return i.get() == capture; });
                if (failure) {
                    resolver.supplyException(failure);
                    return;
                }
                try {
                    if (auto image = window.getRenderingContext()->makeScreenshot(); image.width() != 0) {
                        AFileOutputStream stream(directory / "reference.png");
                        PngImageLoader::save(stream, image);
                    }
                } catch (const AException& e) {
                    aui::logger().warn(LOG_TAG) << "no reference screenshot: " << e.getMessage();
                }
                resolver.supplyValue(directory);
            });
        });
        window.flagRedraw();
    });
}

}   // namespace aui::canvastrace
