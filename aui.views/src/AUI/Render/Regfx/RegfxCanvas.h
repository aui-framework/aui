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

#include <optional>
#include <functional>

#include <vector>
#include <AUI/Render/ACanvas.hpp>
#include <regfx/canvas.hpp>
#include "RegfxRuntime.h"

class RegfxBackend;
class RegfxTexture;

/**
 * @brief ACanvas that records into regfx::Canvas.
 * @details
 * Unlike ADisplayListCanvas, there is no ADrawList in between: regfx batches, clips, composites layers and renders
 * its shapes (analytic anti-aliasing) by itself.
 *
 * State mapping:
 * - clips (rect, rounded rect) are regfx clips; masks and layers are regfx layers (a mask is drawn onto its layer
 *   with `DstIn` before the layer is composited);
 * - transform is the 2D affine part of the matrix (3D rotations are flattened);
 * - opacity is multiplied into the colors.
 *
 * Offscreen canvases (RegfxBackend::beginOffscreen) are separate instances.
 */
namespace regfx {
class Paragraph;
}

class RegfxCanvas final : public ACanvas {
public:
    RegfxCanvas(RegfxBackend& backend, _<RegfxRuntime> runtime);
    ~RegfxCanvas() override;

    /**
     * @brief Starts recording a frame into the surface.
     * @param surface render target
     */
    void begin(regfx::Arc<regfx::Texture> surface);

    /**
     * @brief Encodes the recording to the command buffer and starts over.
     */
    void encode(regfx::CommandBuffer& commandBuffer);

    /**
     * @brief Encodes everything recorded so far to the command buffer and goes on recording to the same surface,
     * keeping the clips, transform and opacity.
     * @details
     * Layers and masks can't be split: they are composited at the flush. See enqueueGlCallback.
     */
    void flush(regfx::CommandBuffer& commandBuffer);

    /**
     * @brief Runs a callback of enqueueGlCallback.
     * @details
     * Called with the callback, the transform of the canvas and the clip as the box (x1, y1, x2, y2) in pixels of the
     * surface (empty if not clipped). Implementation must render everything recorded (flush()) before running the
     * callback, so the callback draws over it.
     */
    using GlCallbackRunner = std::function<void(
        const std::function<void(const glm::mat4& transform)>& callback, const glm::mat4& transform,
        std::optional<glm::vec4> clipBox)>;

    /**
     * @brief Enables enqueueGlCallback.
     */
    void setGlCallbackRunner(GlCallbackRunner runner) {
        mGlCallbackRunner = std::move(runner);
    }

    /**
     * @brief Keeps of the surface only what is inside of the (alpha) mask: the surface is multiplied by the mask.
     * @param position where the mask is drawn
     */
    void intersectWithMask(const _<RegfxTexture>& mask, glm::vec2 position, glm::vec2 size);

    // ACanvas
    size_t save() override;
    bool resetState() noexcept override;
    void restore() override;
    void restore(size_t targetStackSize) override;

    void pushClipRect(const ARect<float>& rect, AClipOp op) override;
    void pushClipRoundedRect(const ARect<float>& rect, float radius, AClipOp op) override;
    void popClipRect() override;

    void pushMask(const _<ITexture>& maskTexture, const glm::vec4& maskRect) override;
    void popMask() override;

    void clear(const AColor& color) override;

    void pushLayer() override;
    void popLayer() override;

    void setTransform(const glm::mat4& transform) override;

    void rectangle(const APaint& paint, glm::vec2 position, glm::vec2 size) override;
    void roundedRectangle(const APaint& paint, glm::vec2 position, glm::vec2 size, float radius) override;
    void rectangleBorder(const APaint& paint, glm::vec2 position, glm::vec2 size, float lineWidth) override;
    void roundedRectangleBorder(
        const APaint& paint, glm::vec2 position, glm::vec2 size, float radius, int borderWidth) override;
    void boxShadow(
        const APaint& paint, glm::vec2 position, glm::vec2 size, float blurRadius, const AColor& color) override;
    void boxShadowInner(
        const APaint& paint, glm::vec2 position, glm::vec2 size, float blurRadius, float spreadRadius,
        float borderRadius, const AColor& color, glm::vec2 offset) override;
    void string(const APaint& paint, glm::vec2 position, const AString& string, const AFontStyle& fs) override;
    void prerenderedString(
        const APaint& paint, glm::vec2 position, const _<aui::IPrerenderedString>& prerenderedString) override;
    /**
     * @brief Draws a shaped line of text with its left top corner at the position.
     */
    void drawText(regfx::Paragraph& paragraph, glm::vec2 position, const AColor& color);

    void glyphRect(
        const _<ITexture>& texture, glm::vec2 position, glm::vec2 size, glm::vec2 u1, glm::vec2 u2,
        const AColor& color, bool isSubpixel) override;
    void lines(const APaint& paint, AArrayView<glm::vec2> points, const ABorderStyle& style, AMetric width) override;
    void points(const APaint& paint, AArrayView<glm::vec2> points, AMetric size) override;
    void lines(
        const APaint& paint, AArrayView<std::pair<glm::vec2, glm::vec2>> points, const ABorderStyle& style,
        AMetric width) override;
    void squareSector(
        const APaint& paint, const glm::vec2& position, const glm::vec2& size, AAngleRadians begin,
        AAngleRadians end) override;
    void backdrops(glm::ivec2 position, glm::ivec2 size, std::span<const ass::Backdrop::Any> backdrops) override;
    void enqueueGlCallback(std::function<void(const glm::mat4& transform)> callback) override;

    _<aui::IMultiStringCanvas> newMultiStringCanvas(const AFontStyle& style) override;
    _<aui::IPrerenderedString> prerenderString(glm::vec2 position, const AString& text, const AFontStyle& fs) override;

    const glm::mat4 getTransform() const noexcept override {
        return transformProduct();
    }
    void setTransformForced(const glm::mat4& transform) noexcept override;

    void translate(const glm::vec2& offset) override;
    void rotate(const glm::vec3& axis, AAngleRadians angle) override;
    void rotate(AAngleRadians angle) override;
    void scale(const glm::vec2& multiplier) override;

    const glm::mat4& getBaseTransform() const noexcept override {
        return mBaseTransform;
    }
    void setBaseTransform(const glm::mat4& transform) noexcept override {
        mBaseTransform = transform;
        mTransformProductDirty = true;
    }

    float getOpacity() const noexcept override {
        return mOpacity;
    }
    void setOpacity(float opacity) noexcept override {
        mOpacity = opacity;
    }

private:
    enum class Kind { CLIP, MASK, LAYER };
    struct ClipInfo {
        regfx::Rect rect;
        float radius = 0.f;   // 0: not rounded
        regfx::ClipOp op = regfx::ClipOp::Intersect;
        regfx::Matrix2D transform;   // the transform the clip was made with
    };
    struct Entry {
        Kind kind;
        uint32_t regfxPosition;   // to restore() regfx::Canvas to
        // masks only
        _<RegfxTexture> mask;
        glm::vec4 maskRect;
        regfx::Matrix2D maskTransform;
        // clips only; to replay them on flush()
        ClipInfo clip {};
    };
    struct State {
        glm::mat4 transform;
        glm::mat4 baseTransform;
        float opacity;
        size_t stackSize;
    };

    /**
     * @brief Brings the transform of regfx::Canvas to getTransform().
     * @return false if the transform is degenerate and nothing is visible.
     */
    bool prepare();
    void syncRegfxTransform();
    regfx::Matrix2D currentMatrix() const;

    /**
     * @brief mBaseTransform * mTransform, computed lazily. RegfxCanvas::prepare calls it for every drawing op; the
     * product per op showed up as a hot spot in frame profiles.
     */
    const glm::mat4& transformProduct() const noexcept {
        if (mTransformProductDirty) {
            // an identity base transform is the common case: views translate themselves for every draw op
            mTransformProduct = (mBaseTransform == glm::mat4(1.f)) ? mTransform : mBaseTransform * mTransform;
            mTransformProductDirty = false;
        }
        return mTransformProduct;
    }
    void popKind(Kind kind);
    void unwindTo(size_t stackSize);
    void drawTextured(const regfx::Paint& paintTemplate, const struct ATexturedBrush& brush, const AColor& tint,
                      glm::vec2 position, glm::vec2 size, float radius);
    void fillShape(const APaint& paint, glm::vec2 position, glm::vec2 size, float radius);

    RegfxBackend& mBackend;
    _<RegfxRuntime> mRuntime;

    /**
     * @return false for a render target of another (lost and replaced) runtime: its GPU memory is gone. Uploaded
     * textures are raster images that any context draws.
     */
    [[nodiscard]]
    bool isDrawable(const RegfxTexture& texture) const noexcept;
    regfx::Canvas mCanvas;
    regfx::Matrix2D mApplied;   // what regfx::Canvas's transform is now (relative to the surface)
    uint32_t mBaseSaveCount = 0;

    std::vector<Entry> mStack;
    std::vector<State> mStates;
    glm::mat4 mTransform = glm::mat4(1.f);
    glm::mat4 mBaseTransform = glm::mat4(1.f);
    mutable glm::mat4 mTransformProduct = glm::mat4(1.f);   // cache of mBaseTransform * mTransform
    mutable bool mTransformProductDirty = true;
    float mOpacity = 1.f;
    bool mHasSurface = false;
    GlCallbackRunner mGlCallbackRunner;
};
