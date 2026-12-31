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

#include <AUI/IO/AFileInputStream.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/AFontManager.h>
#include <AUI/Render/ACanvas.hpp>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ITexture.h>

static const ALogCategory LOG_TAG { "canvastrace" };

namespace aui::canvastrace {
using namespace format;

struct Trace::Impl {
    glm::uvec2 size;
    AString renderer;
    AJson::Array commands;

    struct Texture {
        AImage image;
        _<ITexture> uploaded;
    };
    std::vector<Texture> textures;
    std::vector<_<AFont>> fonts;

    /// strings of "text" commands, shaped once for the canvas
    std::vector<_<aui::IPrerenderedString>> strings;
    const void* preparedFor = nullptr;

    _<ITexture> texture(const AJson& index) {
        const int i = index.asInt();
        return i < 0 ? nullptr : textures.at(i).uploaded;
    }

    AFontStyle fontStyle(const AJson& json) {
        const auto& a = json.asArray();
        AFontStyle style;
        if (const int font = a.at(0).asInt(); font >= 0 && fonts.at(font)) {
            style.font = fonts[font];
        }
        style.size = a.at(1).asInt();
        style.fontRendering = FontRendering(a.at(2).asInt());
        style.color = toColor(a.at(3));
        style.lineThrough = a.at(4).asBool();
        style.overline = a.at(5).asBool();
        style.underline = a.at(6).asBool();
        style.italic = a.at(7).asBool();
        style.bold = a.at(8).asBool();
        style.align = ATextAlign(a.at(9).asInt());
        style.lineSpacing = a.at(10).asInt();
        return style;
    }

    APaint paint(const AJson& json) {
        const auto& a = json.asArray();
        const auto& brush = a.at(0).asArray();
        const auto& kind = brush.at(0).asString();
        APaint result;
        if (kind == "solid") {
            result.brush = ASolidBrush { toColor(brush.at(1)) };
        } else if (kind == "gradient") {
            ALinearGradientBrush gradient;
            for (const auto& entry : brush.at(1).asArray()) {
                gradient.colors.push_back({ number(entry.asArray().at(0)), toColor(entry.asArray().at(1)) });
            }
            gradient.rotation = AAngleRadians(number(brush.at(2)));
            result.brush = std::move(gradient);
        } else if (kind == "texture") {
            ATexturedBrush textured;
            textured.texture = texture(brush.at(1));
            if (!brush.at(2).isNull()) {
                textured.uv1 = toVec(brush.at(2));
            }
            if (!brush.at(3).isNull()) {
                textured.uv2 = toVec(brush.at(3));
            }
            textured.imageRendering = ImageRendering(brush.at(4).asInt());
            textured.repeat = Repeat(brush.at(5).asInt());
            textured.premultiplied = brush.at(6).asBool();
            result.brush = std::move(textured);
        }
        result.color = toColor(a.at(1));
        result.blending = Blending(a.at(2).asInt());
        result.opacity = number(a.at(3));
        return result;
    }

    static ARect<float> rect(const AJson& json) {
        const auto v = toVec4(json);
        return { .p1 = { v.x, v.y }, .p2 = { v.z, v.w } };
    }

    static ABorderStyle borderStyle(const AJson& json) {
        if (!json.isArray()) {
            return ABorderStyle::Solid {};
        }
        ABorderStyle::Dashed dashed;
        dashed.spaceBetweenDashes.reset();
        if (const auto& v = json.asArray().at(0); !v.isNull()) {
            dashed.dashWidth = number(v);
        }
        if (const auto& v = json.asArray().at(1); !v.isNull()) {
            dashed.spaceBetweenDashes = number(v);
        }
        return dashed;
    }

    static std::vector<glm::vec2> points(const AJson& json) {
        std::vector<glm::vec2> result;
        for (const auto& p : json.asArray()) {
            result.push_back(toVec(p));
        }
        return result;
    }

    /// textures and strings of one renderer
    void prepare(ARenderContext& context) {
        if (preparedFor == &context.backend) {
            return;
        }
        preparedFor = &context.backend;
        strings.clear();
        for (auto& texture : textures) {
            texture.uploaded = nullptr;
            if (texture.image.width() == 0) {
                continue;
            }
            texture.uploaded = context.backend.createTexture(texture.image.size(), texture.image.format(),
                                                             TextureFilter::LINEAR);
            if (texture.uploaded) {
                texture.uploaded->upload(texture.image);
            }
        }
    }

    void play(ARenderContext& context) {
        prepare(context);
        auto& canvas = context.canvas;
        const auto base = canvas.save();
        size_t text = 0;
        for (const auto& command : commands) {
            const auto& a = command.asArray();
            const auto& name = a.at(0).asString();
            const auto arg = [&a](size_t i) -> const AJson& { return a.at(i + 1); };
            const auto scalar = [&](size_t i) { return number(arg(i)); };

            if (name == "save") {
                canvas.save();
            } else if (name == "restore") {
                canvas.restore();
            } else if (name == "restoreTo") {
                canvas.restore(base + 1 + arg(0).asInt());
            } else if (name == "setTransform") {
                canvas.setTransform(toMatrix(arg(0)));
            } else if (name == "setTransformForced") {
                canvas.setTransformForced(toMatrix(arg(0)));
            } else if (name == "setBaseTransform") {
                canvas.setBaseTransform(toMatrix(arg(0)));
            } else if (name == "translate") {
                canvas.translate(toVec(arg(0)));
            } else if (name == "scale") {
                canvas.scale(toVec(arg(0)));
            } else if (name == "rotate") {
                const auto& axis = arg(0).asArray();
                canvas.rotate({ number(axis.at(0)), number(axis.at(1)), number(axis.at(2)) },
                              AAngleRadians(scalar(1)));
            } else if (name == "opacity") {
                canvas.setOpacity(scalar(0));
            } else if (name == "pushClipRect") {
                canvas.pushClipRect(rect(arg(0)), AClipOp(arg(1).asInt()));
            } else if (name == "pushClipRoundedRect") {
                canvas.pushClipRoundedRect(rect(arg(0)), scalar(1), AClipOp(arg(2).asInt()));
            } else if (name == "popClipRect") {
                canvas.popClipRect();
            } else if (name == "pushMask") {
                canvas.pushMask(texture(arg(0)), toVec4(arg(1)));
            } else if (name == "popMask") {
                canvas.popMask();
            } else if (name == "pushLayer") {
                canvas.pushLayer();
            } else if (name == "popLayer") {
                canvas.popLayer();
            } else if (name == "clear") {
                canvas.clear(toColor(arg(0)));
            } else if (name == "rectangle") {
                canvas.rectangle(paint(arg(0)), toVec(arg(1)), toVec(arg(2)));
            } else if (name == "roundedRectangle") {
                canvas.roundedRectangle(paint(arg(0)), toVec(arg(1)), toVec(arg(2)), scalar(3));
            } else if (name == "rectangleBorder") {
                canvas.rectangleBorder(paint(arg(0)), toVec(arg(1)), toVec(arg(2)), scalar(3));
            } else if (name == "roundedRectangleBorder") {
                canvas.roundedRectangleBorder(paint(arg(0)), toVec(arg(1)), toVec(arg(2)), scalar(3),
                                              arg(4).asInt());
            } else if (name == "boxShadow") {
                canvas.boxShadow(paint(arg(0)), toVec(arg(1)), toVec(arg(2)), scalar(3), toColor(arg(4)));
            } else if (name == "boxShadowInner") {
                canvas.boxShadowInner(paint(arg(0)), toVec(arg(1)), toVec(arg(2)), scalar(3), scalar(4), scalar(5),
                                      toColor(arg(6)), toVec(arg(7)));
            } else if (name == "squareSector") {
                canvas.squareSector(paint(arg(0)), toVec(arg(1)), toVec(arg(2)), AAngleRadians(scalar(3)),
                                    AAngleRadians(scalar(4)));
            } else if (name == "lines") {
                auto list = points(arg(1));
                canvas.lines(paint(arg(0)), AArrayView<glm::vec2>(list), borderStyle(arg(2)),
                             AMetric(scalar(3), AMetric::T_PX));
            } else if (name == "linePairs") {
                const auto list = points(arg(1));
                std::vector<std::pair<glm::vec2, glm::vec2>> pairs;
                for (size_t i = 0; i + 1 < list.size(); i += 2) {
                    pairs.emplace_back(list[i], list[i + 1]);
                }
                canvas.lines(paint(arg(0)), AArrayView<std::pair<glm::vec2, glm::vec2>>(pairs), borderStyle(arg(2)),
                             AMetric(scalar(3), AMetric::T_PX));
            } else if (name == "points") {
                auto list = points(arg(1));
                canvas.points(paint(arg(0)), AArrayView<glm::vec2>(list), AMetric(scalar(2), AMetric::T_PX));
            } else if (name == "backdrops") {
                std::vector<ass::Backdrop::Any> effects;
                for (const auto& effect : arg(2).asArray()) {
                    const auto& e = effect.asArray();
                    const auto& kind = e.at(0).asString();
                    if (kind == "blur") {
                        effects.emplace_back(ass::Backdrop::GaussianBlur { AMetric(number(e.at(1)), AMetric::T_PX) });
                    } else if (kind == "blurCustom") {
                        effects.emplace_back(ass::Backdrop::GaussianBlurCustom {
                          .radius = AMetric(number(e.at(1)), AMetric::T_PX), .downscale = e.at(2).asInt() });
                    } else {
                        effects.emplace_back(ass::Backdrop::LiquidFluid {});
                    }
                }
                canvas.backdrops(glm::ivec2(toVec(arg(0))), glm::ivec2(toVec(arg(1))), effects);
            } else if (name == "string") {
                canvas.string(paint(arg(0)), toVec(arg(1)), arg(2).asString(), fontStyle(arg(3)));
            } else if (name == "text") {
                if (text == strings.size()) {
                    auto multiString = canvas.newMultiStringCanvas(fontStyle(arg(0)));
                    for (const auto& run : arg(1).asArray()) {
                        const auto utf32 = run.asArray().at(1).asString().toUtf32();
                        multiString->addString(toVec(run.asArray().at(0)), std::u32string_view(utf32));
                    }
                    strings.push_back(multiString->finalize());
                }
                if (auto& string = strings[text++]) {
                    canvas.prerenderedString(APaint {}, {}, string);
                }
            } else if (name == "glyphRect") {
                canvas.glyphRect(texture(arg(0)), toVec(arg(1)), toVec(arg(2)), toVec(arg(3)), toVec(arg(4)),
                                 toColor(arg(5)), arg(6).asBool());
            } else if (name != "unsupported") {
                throw AException("canvas trace: unknown command {}"_format(name));
            }
        }
        canvas.restore(base);
    }
};

Trace::Trace(_unique<Impl> impl) : mImpl(std::move(impl)) {}
Trace::~Trace() = default;

_<Trace> Trace::load(const APath& directory) {
    const auto json = AJson::fromStream(AFileInputStream(directory / "frame.json"));
    if (json["version"].asInt() != VERSION) {
        throw AException("canvas trace: unsupported version {}"_format(json["version"].asInt()));
    }
    auto impl = std::make_unique<Impl>();
    impl->size = glm::uvec2(toVec(json["size"]));
    impl->renderer = json["renderer"].asString();
    impl->commands = json["commands"].asArray();

    // the trace may come from elsewhere: it must not make us read outside of its folder
    const auto fileOf = [&directory](const AJson& entry) {
        const auto& file = entry["file"].asString();
        if (file.contains("..") || APath(file).isAbsolute()) {
            throw AException("canvas trace: bad file name {}"_format(file));
        }
        return directory / file;
    };

    for (const auto& entry : json["textures"].asArray()) {
        auto& texture = impl->textures.emplace_back();
        if (entry.isNull()) {
            continue;
        }
        const auto png = AImage::fromFile(fileOf(entry));
        if (!png) {
            throw AException("canvas trace: unreadable texture");
        }
        const glm::uvec2 size = png->size();
        const bool alphaOnly = entry["alphaOnly"].asBool();
        texture.image = AImage(size, alphaOnly ? APixelFormat::R8_UNORM : APixelFormat::R8G8B8A8_UNORM);
        for (unsigned y = 0; y < size.y; ++y) {
            for (unsigned x = 0; x < size.x; ++x) {
                const auto color = png->get({ x, y });
                if (alphaOnly) {
                    texture.image.modifiableBuffer().data()[size_t(y) * size.x + x] =
                        char(uint8_t(glm::round(color.a * 255.f)));
                } else {
                    texture.image.set({ x, y }, color);
                }
            }
        }
    }

    for (const auto& entry : json["fonts"].asArray()) {
        try {
            impl->fonts.push_back(_new<AFont>(&AFontManager::inst(), fileOf(entry)));
        } catch (const AException& e) {
            aui::logger().warn(LOG_TAG) << "the default font is used instead of an unreadable one: " << e.getMessage();
            impl->fonts.emplace_back(nullptr);
        }
    }

    return aui::ptr::manage_shared(new Trace(std::move(impl)));
}

glm::uvec2 Trace::size() const noexcept { return mImpl->size; }

const AString& Trace::capturedWith() const noexcept { return mImpl->renderer; }

void Trace::play(ARenderContext context) { mImpl->play(context); }

namespace {
class PlayerView final : public AView {
public:
    explicit PlayerView(_<Trace> trace) : mTrace(std::move(trace)) {}

    void render(ARenderContext context) override {
        try {
            mTrace->play(context);
        } catch (const AException& e) {
            aui::logger().err(LOG_TAG) << "unable to play the frame: " << e;
        }
    }

private:
    _<Trace> mTrace;
};
}   // namespace

_<AView> Trace::view(_<Trace> trace) { return _new<PlayerView>(std::move(trace)); }

}   // namespace aui::canvastrace
