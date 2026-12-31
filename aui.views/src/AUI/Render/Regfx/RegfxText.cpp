/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "RegfxText.h"
#include "RegfxCanvas.h"

#include <AUI/Common/AByteBuffer.h>
#include <AUI/Logging/ALogger.h>
#include <limits>

static const ALogCategory LOG_TAG { "RegfxText" };

// shaped lines kept between frames; layouts measure the same words over and over
static constexpr size_t CACHE_LIMIT = 8192;

RegfxTextEngine::RegfxTextEngine(regfx::Device& device)
  : mFontManager(&mLibrary, &device), mCollection(regfx::FontCollection::Create(&mFontManager)) {
    mCollection->addSystemFonts();   // fallback for characters the application's fonts don't cover
}

const RegfxTextEngine::Face& RegfxTextEngine::face(const _<AFont>& font) {
    if (auto it = mFaces.find(font.get()); it != mFaces.end()) {
        return it->second;
    }
    Face result { .font = font };
    try {
        const auto data = font->readData();
        if (auto typeface = mFontManager.loadTypeface(
                std::span(reinterpret_cast<const uint8_t*>(data.data()), data.getSize()))) {
            // a family of its own: AUI has already chosen the exact face, regfx must not pick or synthesize another
            result.family = "aui-font-" + std::to_string(mFaces.size());
            result.style = typeface->getStyle();
            mCollection->addTypeface(typeface, result.family);
        }
    } catch (const AException& e) {
        aui::logger().err(LOG_TAG) << "Unable to load a font: " << e;
    }
    return mFaces.emplace(font.get(), std::move(result)).first->second;
}

std::shared_ptr<RegfxTextEngine::Line> RegfxTextEngine::shape(const AFontStyle& style, std::u32string_view text) {
    Key key { style.font.get(), style.size, std::u32string(text) };
    if (auto it = mCache.find(key); it != mCache.end()) {
        return it->second;
    }
    auto line = std::make_shared<Line>();
    if (!text.empty() && style.font) {
        const auto& f = face(style.font);
        regfx::ParagraphStyle paragraphStyle;
        paragraphStyle.align = regfx::TextAlign::Left;
        auto& textStyle = paragraphStyle.text_style;
        if (!f.family.empty()) {
            textStyle.font_families = { f.family };
            textStyle.font_style = f.style;
        }
        textStyle.font_size = float(style.size);
        textStyle.font_hinting = regfx::FontHinting::Slight;

        regfx::ParagraphBuilder builder(mCollection, std::move(paragraphStyle));
        builder.addText(text);
        line->paragraph = std::move(builder).build();
        // the caret after the last character covers trailing spaces; it is at the left side of right-to-left text,
        // whose width is the one of the line
        const auto metrics = line->paragraph->getLineMetrics();
        line->width = glm::max(line->paragraph->getCaret(line->paragraph->getText().size()).rect.min_x,
                               metrics.empty() ? 0.f : metrics.front().width);
        line->baseline = line->paragraph->getAlphabeticBaseline();
    }
    if (mCache.size() >= CACHE_LIMIT) {
        mCache.clear();   // lines still in use are held by their prerendered strings
    }
    mCache.emplace(std::move(key), line);
    return line;
}

float RegfxTextEngine::measureLine(const AFontStyle& style, std::u32string_view line) {
    return shape(style, line)->width;
}

float RegfxTextEngine::spaceWidth(const AFontStyle& style) {
    return measureLine(style, U" ");
}

namespace {

struct Placed {
    glm::vec2 position;   // of the paragraph's left top corner
    std::shared_ptr<RegfxTextEngine::Line> line;
};

class RegfxPrerenderedString final : public IRenderer::IPrerenderedString {
public:
    RegfxPrerenderedString(
        _<RegfxRuntime> runtime, std::vector<Placed> lines, AColor color, int width, int height)
      : mRuntime(std::move(runtime)), mLines(std::move(lines)), mColor(color), mWidth(width), mHeight(height) {}

    void draw(ACanvas& canvas) override {
        if (drawToRecorder(canvas)) {
            return;
        }
        auto regfxCanvas = dynamic_cast<RegfxCanvas*>(&canvas);
        if (!regfxCanvas) {
            return;
        }
        for (const auto& [position, line] : mLines) {
            regfxCanvas->drawText(*line->paragraph, position, mColor);
        }
    }

    int getWidth() override { return mWidth; }
    int getHeight() override { return mHeight; }

private:
    _<RegfxRuntime> mRuntime;   // the paragraphs use its fonts
    std::vector<Placed> mLines;
    AColor mColor;
    int mWidth;
    int mHeight;
};

class RegfxMultiStringCanvas final : public IRenderer::IMultiStringCanvas {
public:
    RegfxMultiStringCanvas(_<RegfxRuntime> runtime, const AFontStyle& style)
      : mRuntime(std::move(runtime)), mStyle(style) {}

    void addString(const glm::vec2& position, AStringView text) noexcept override {
        const auto utf32 = AString(text).toUtf32();
        addString(position, std::u32string_view(utf32));
    }

    void addString(const glm::vec2& position, std::u32string_view text) noexcept override {
        rememberRun(position, text);
        float baseline = position.y;
        for (size_t begin = 0;;) {
            const auto end = text.find(U'\n', begin);
            addLine({ position.x, baseline }, text.substr(begin, end - begin));
            if (end == std::u32string_view::npos) {
                break;
            }
            begin = end + 1;
            baseline += float(mStyle.getLineHeight());
            nextLine();
        }
        mHeight = glm::max(mHeight, int(glm::ceil(baseline)) + mStyle.getLineHeight());
    }

    _<IRenderer::IPrerenderedString> finalize() noexcept override {
        auto result = _new<RegfxPrerenderedString>(mRuntime, std::move(mLines), mStyle.color, mWidth, mHeight);
        attachSource(*result, mStyle);
        return result;
    }

private:
    void addLine(glm::vec2 position, std::u32string_view text) {
        auto line = mRuntime->text().shape(mStyle, text);

        // a position before each character and one after the last, for cursors and selections (whole pixels)
        const int y = int(glm::floor(position.y));
        if (line->paragraph) {
            size_t offset = 0;
            for (char32_t c : text) {
                const auto x = line->paragraph->getCaret(offset).rect.min_x;
                notifySymbolAdded({ { int(glm::floor(position.x + x)), y } });
                offset += c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
            }
        }
        notifySymbolAdded({ { int(glm::floor(position.x + line->width)), y } });

        mWidth = glm::max(mWidth, int(glm::ceil(position.x + line->width)));
        if (line->paragraph) {
            mLines.push_back({ { position.x, position.y - line->baseline }, std::move(line) });
        }
    }

    _<RegfxRuntime> mRuntime;
    AFontStyle mStyle;
    std::vector<Placed> mLines;
    int mWidth = 0;
    int mHeight = 0;
};

}   // namespace

_<IRenderer::IMultiStringCanvas> newRegfxMultiStringCanvas(const _<RegfxRuntime>& runtime, const AFontStyle& style) {
    return _new<RegfxMultiStringCanvas>(runtime, style);
}
