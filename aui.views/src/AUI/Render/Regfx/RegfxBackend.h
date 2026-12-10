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

#include <functional>
#include <optional>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ARender/AUIRenderer.h>
#include "RegfxRuntime.h"
#include "RegfxCanvas.h"
#include "RegfxTexture.h"

/**
 * @brief IRendererBackend of the regfx renderer.
 * @details
 * `RegfxCanvas` draws by itself, so the batch drawing methods of IRendererBackend (solidRectangles, etc.) are never
 * called and do nothing. What the backend provides to the rest of AUI is textures, offscreen render passes, text and
 * readback.
 */
class RegfxBackend final : public IRendererBackend {
public:
    explicit RegfxBackend(_<RegfxRuntime> runtime);
    ~RegfxBackend() override;

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @brief Encodes the offscreen passes finished since the last call. They go before the frame itself.
     */
    void encodeOffscreen(regfx::CommandBuffer& commandBuffer);
    void encodeOffscreenAndSubmit();

    /**
     * @brief Runs a callback of ACanvas::enqueueGlCallback recorded on the canvas of an offscreen pass.
     * @details
     * Called with the canvas of the pass, its render target, the callback, the transform of the canvas and the clip box
     * in pixels of the target. Same contract as RegfxCanvas::GlCallbackRunner: the implementation renders what the pass
     * has recorded so far before running the callback.
     */
    using OffscreenGlCallbackRunner = std::function<void(
        RegfxCanvas& canvas, RegfxTexture& target, const std::function<void(const glm::mat4& transform)>& callback,
        const glm::mat4& transform, std::optional<glm::vec4> clipBox)>;

    /**
     * @brief Enables ACanvas::enqueueGlCallback inside of offscreen passes (i.e., in ARedrawBoundary).
     * @details
     * Set by the frame renderer of the window being drawn, for the time of its frame: the OpenGL objects the runner
     * uses belong to the context of that window. Passes begun without a runner skip the callbacks.
     */
    void setOffscreenGlCallbackRunner(OffscreenGlCallbackRunner runner) {
        mOffscreenGlCallbackRunner = std::move(runner);
    }

    _<IRenderer::IMultiStringCanvas> newMultiStringCanvas(const AFontStyle& style) override;
    _<IRenderer::IPrerenderedString> prerenderString(glm::vec2 position, const AString& text, const AFontStyle& fs) override;
    _<ITexture> createTexture(glm::u32vec2 size, APixelFormat format, TextureFilter filter) override;
    AImage readback(const _<ITexture>& texture) override;
    AImage textureImage(const _<ITexture>& texture) override;

    _unique<IOffscreenRenderPass> beginOffscreen(const _<ITexture>& renderTarget) override;
    void endOffscreen(_unique<IOffscreenRenderPass> pass) override;

    void setAllowRenderToTexture(bool allow) override {
        mAllowRenderToTexture = allow;
    }
    bool allowRenderToTexture() const noexcept override {
        return mAllowRenderToTexture;
    }

    // Not used: see the class description.
    void solidRectangles(const ADrawList::SolidRectangles&, const glm::mat4&, const APaint&) override {}
    void gradientRectangles(const ADrawList::GradientRectangles&, const glm::mat4&, const APaint&) override {}
    void texturedRectangles(const ADrawList::TexturedRectangles&, const glm::mat4&, const APaint&) override {}
    void solidRoundedRectangles(const ADrawList::SolidRoundedRectangles&, const glm::mat4&, const APaint&) override {}
    void gradientRoundedRectangles(const ADrawList::GradientRoundedRectangles&, const glm::mat4&, const APaint&) override {}
    void texturedRoundedRectangles(const ADrawList::TexturedRoundedRectangles&, const glm::mat4&, const APaint&) override {}
    void rectangleBorders(const ADrawList::RectangleBorders&, const glm::mat4&, const APaint&) override {}
    void roundedRectangleBorders(const ADrawList::RoundedRectangleBorders&, const glm::mat4&, const APaint&) override {}
    void boxShadow(const ADrawList::BoxShadow&, const glm::mat4&, const APaint&) override {}
    void boxShadowInner(const ADrawList::BoxShadowInner&, const glm::mat4&, const APaint&) override {}
    void glyphs(const ADrawList::Glyphs&, const glm::mat4&, const APaint&) override {}
    void lines(const ADrawList::Lines&, const glm::mat4&, const APaint&) override {}
    void points(const ADrawList::Points&, const glm::mat4&, const APaint&) override {}
    void lines(const ADrawList::LineBatches&, const glm::mat4&, const APaint&) override {}
    void squareSector(const ADrawList::SquareSector&, const glm::mat4&, const APaint&) override {}
    void backdrops(glm::ivec2, glm::ivec2, std::span<const ass::Backdrop::Preprocessed>) override {}
    void setRenderTarget(const _<ITexture>&, glm::uvec2) override {}
    void setClipRect(const ARect<float>&) override {}
    glm::uvec2 getViewportSize() const override { return mFrameSize; }
    void setRenderMaskMode(bool) override {}
    void clear(const AColor&) override {}
    void beginRenderPass(const _<ITexture>&) override {}
    void endRenderPass() override {}
    void flush() override {}
    /**
     * @brief Pixels of the window to the clip space: raw OpenGL of ACanvas::enqueueGlCallback
     * (ASpineView) multiplies the canvas transform by it.
     */
    glm::mat4 getProjectionMatrix() const override {
        return glm::ortho(0.f, float(mFrameSize.x), float(mFrameSize.y), 0.f, -1.f, 1.f);
    }

    /**
     * @brief Size of the window frame being recorded; the backend is shared by windows.
     */
    void setFrameSize(glm::uvec2 size) noexcept { mFrameSize = size; }
    void setMask(const _<ITexture>&, const glm::vec4&) override {}
    AMergedMask mergeMasks(
        const _<ITexture>& mask1, const glm::vec4& mask1Rect, const _<ITexture>& mask2,
        const glm::vec4& mask2Rect) override;
    _<ITexture> createRectMask(
        const ARect<float>& rect, bool inverted, const ARect<float>& bounds, const glm::mat4& transform) override;
    _<ITexture> createRoundedRectMask(
        const ARect<float>& rect, float radius, bool inverted, const ARect<float>& bounds,
        const glm::mat4& transform) override;

private:
    class OffscreenPass;

    _<RegfxRuntime> mRuntime;
    std::vector<_unique<OffscreenPass>> mPending;
    bool mAllowRenderToTexture = true;
    OffscreenGlCallbackRunner mOffscreenGlCallbackRunner;
    glm::uvec2 mFrameSize { 1 };
};
