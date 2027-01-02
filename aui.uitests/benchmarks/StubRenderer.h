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

#pragma once

#include <AUI/Render/IRenderer.h>
#include <AUI/Render/ITexture.h>

namespace {

class StubRenderer : public IRenderer {
public:
    class StubPrerenderedString : public IPrerenderedString {
    public:
        void draw() override {}
        ~StubPrerenderedString() override = default;
        int getWidth() override { return 1; }
        int getHeight() override { return 1; }
    };

    StubRenderer() = default;
    ~StubRenderer() override = default;
    _<IMultiStringCanvas> newMultiStringCanvas(const AFontStyle& style) override {
        class Stub : public IMultiStringCanvas {
        public:
            ~Stub() override = default;
            void addString(const glm::ivec2& position, AStringView text) noexcept override {}
            void addString(const glm::ivec2& position, std::u32string_view text) noexcept override {}
            _<IRenderer::IPrerenderedString> finalize() noexcept override { return _new<StubPrerenderedString>(); }
        };
        return _new<Stub>();
    }
    void rectangle(const ABrush& brush, glm::vec2 position, glm::vec2 size) override {}
    void roundedRectangle(const ABrush& brush, glm::vec2 position, glm::vec2 size, float radius) override {}
    void rectangleBorder(const ABrush& brush, glm::vec2 position, glm::vec2 size, float lineWidth) override {}
    void roundedRectangleBorder(
        const ABrush& brush, glm::vec2 position, glm::vec2 size, float radius, float borderWidth) override {}
    void boxShadow(glm::vec2 position, glm::vec2 size, float blurRadius, const AColor& color) override {}
    void boxShadowInner(
        glm::vec2 position, glm::vec2 size, float blurRadius, float spreadRadius, float borderRadius,
        const AColor& color, glm::vec2 offset) override {}
    void string(glm::vec2 position, const AString& string, const AFontStyle& fs) override {}
    _<IPrerenderedString> prerenderString(glm::vec2 position, const AString& text, const AFontStyle& fs) override {
        return _new<StubPrerenderedString>();
    }
    void lines(const ABrush& brush, AArrayView<glm::vec2> points, const ABorderStyle& style, AMetric width) override {}
    void points(const ABrush& brush, AArrayView<glm::vec2> points, AMetric size) override {}
    void
    lines(const ABrush& brush, AArrayView<std::pair<glm::vec2, glm::vec2>> points, const ABorderStyle& style,
          AMetric width) override {}
    void squareSector(
        const ABrush& brush, const glm::vec2& position, const glm::vec2& size, AAngleRadians begin,
        AAngleRadians end) override {}
    void pushMaskBefore() override {}
    void pushMaskAfter() override {}
    void popMaskBefore() override {}
    void popMaskAfter() override {}
    void setBlending(Blending blending) override {}
    [[nodiscard]] _unique<IRenderViewToTexture> newRenderViewToTexture() noexcept override { return nullptr; }
    void setWindow(ASurface* window) override {}
    glm::mat4 getProjectionMatrix() const override { return glm::mat4(1.0f); }

protected:
    _unique<ITexture> createNewTexture() override {
        class Stub : public ITexture {
        public:
            void setImage(AImageView image) override {}
            ~Stub() override = default;
        };
        return std::make_unique<Stub>();
    }
    void backdrops(glm::ivec2 position, glm::ivec2 size, std::span<ass::Backdrop::Preprocessed> backdrops) override {}
};

}   // namespace
