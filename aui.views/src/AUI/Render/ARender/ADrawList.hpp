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

#include <variant>
#include <functional>
#include <AUI/Render/ABorderStyle.h>
#include <AUI/ASS/Property/Backdrop.h>
#include <AUI/Font/AFontStyle.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Common/AVector.h>
#include <AUI/Render/ABrush.h>
#include <AUI/Render/APaint.hpp>
#include <glm/glm.hpp>
#include <AUI/Geometry2D/ARect.h>
#include <AUI/Render/ITexture.h>
#include <AUI/Render/IRendererText.hpp>
#include <AUI/Render/AClipOp.hpp>

class IRenderer;
class IRendererBackend;

class API_AUI_VIEWS ADrawList {
public:
    struct RectInstance {
        glm::vec2 position;
        glm::vec2 size;
        AColor color;
    };
    struct SolidRectangles {
        AVector<RectInstance> instances;
    };
    struct GradientRectangles {
        AVector<RectInstance> instances;
        AStaticVector<ALinearGradientBrush::ColorEntry, 2> colors;
        AAngleRadians rotation;
    };
    struct TexturedRectangles {
        AVector<RectInstance> instances;
        _<ITexture> texture;
        glm::vec2 uv1 = { 0.f, 0.f };
        glm::vec2 uv2 = { 1.f, 1.f };
        bool premultiplied = false;
    };
    struct SolidRoundedRectangles {
        AVector<RectInstance> instances;
        float radius = {};
    };
    struct GradientRoundedRectangles {
        AVector<RectInstance> instances;
        float radius = {};
        AStaticVector<ALinearGradientBrush::ColorEntry, 2> colors;
        AAngleRadians rotation;
    };
    struct TexturedRoundedRectangles {
        AVector<RectInstance> instances;
        float radius = {};
        _<ITexture> texture;
        glm::vec2 uv1 = { 0.f, 0.f };
        glm::vec2 uv2 = { 1.f, 1.f };
        bool premultiplied = false;
    };
    struct RectangleBorders {
        AVector<RectInstance> instances;
        float lineWidth = {};
    };
    struct RoundedRectangleBorders {
        AVector<RectInstance> instances;
        float radius = {};
        int borderWidth = {};
    };
    struct BoxShadow {
        glm::vec2 position;
        glm::vec2 size;
        float blurRadius = {};
        AColor color;
    };
    struct BoxShadowInner {
        glm::vec2 position;
        glm::vec2 size;
        float blurRadius = {};
        float spreadRadius = {};
        float borderRadius = {};
        AColor color;
        glm::vec2 offset;
    };
    struct GlyphInstance {
        glm::vec2 position;
        glm::vec2 size;
        glm::vec2 u1;
        glm::vec2 u2;
        AColor color;
    };
    struct Glyphs {
        AVector<GlyphInstance> instances;
        _<ITexture> texture;
        AColor color;
        bool isSubpixel = {};
    };
    struct Lines {
        AVector<glm::vec2> points;
        ABorderStyle style;
        AMetric width;
    };
    struct LineBatches {
        AVector<std::pair<glm::vec2, glm::vec2>> points;
        ABorderStyle style;
        AMetric width;
    };
    struct Points {
        AVector<glm::vec2> points;
        AMetric size;
    };
    struct SquareSector {
        glm::vec2 position;
        glm::vec2 size;
        AAngleRadians begin;
        AAngleRadians end;
    };
    struct Backdrop {
        glm::ivec2 position;
        glm::ivec2 size;
        AVector<ass::Backdrop::Any> backdrops;
    };

    /**
     * @brief Escape hatch: an arbitrary callback invoked at this exact point of the draw list, allowed to
     * issue raw OpenGL calls. See [ACanvas::enqueueGlCallback] before using this.
     */
    struct CustomGlCallback {
        std::function<void(const glm::mat4& transform)> callback;
    };

    struct PushClipRect {
        ARect<float> rect;
        AClipOp op;
    };
    struct PushClipRoundedRect {
        ARect<float> rect;
        float radius;
        AClipOp op;
    };
    struct PopClipRect {};
    struct Clear {
        AColor color;
    };
    struct PushLayer {};
    struct PopLayer {};
    struct PushMask {
        _<ITexture> mask;
        glm::vec4 maskRect;
    };
    struct PopMask {};

    struct LogicalMask {
        enum class Type {
            Texture,
            Rect,
            RoundedRect
        } type;

        AClipOp op = AClipOp::OP_INTERSECT;

        ARect<float> rect;
        float radius = 0.f;

        _<ITexture> texture;
        glm::vec4 maskRect;

        glm::mat4 transform;
    };

    struct StoredCommand {
        using Command = std::variant<
            SolidRectangles, GradientRectangles, TexturedRectangles, SolidRoundedRectangles, GradientRoundedRectangles,
            TexturedRoundedRectangles, RectangleBorders, RoundedRectangleBorders, BoxShadow, BoxShadowInner, Glyphs,
            Lines, LineBatches, Points, SquareSector, Backdrop, CustomGlCallback, PushClipRect, PushClipRoundedRect, PopClipRect, Clear, PushLayer, PopLayer, PushMask, PopMask>;
        Command command;
        glm::mat4 transform;
        APaint paint;

        /// visible part of the command, i.e., clipped
        ARect<float> worldBoundingBox;
        /// boxes of the commands merged into this one; empty if nothing was merged
        AVector<ARect<float>> pieces;
        ARect<float> clipRect;
        bool culled = false;
        bool isObscured = false;
        AVector<LogicalMask> activeMasks;
        _<ITexture> mask;
        glm::vec4 maskRect;
    };

    struct RenderPass {
        _<ITexture> target;
        glm::uvec2 size;
        AVector<StoredCommand> entities;
    };

    void add(StoredCommand::Command cmd, const glm::mat4& transform, APaint paint);

    static void applyTransform(StoredCommand::Command& command, const glm::mat4& transform);

    /**
     * @brief Multiplies alpha of every color the command carries by opacity.
     */
    static void applyOpacity(StoredCommand::Command& command, float opacity);
    static ARect<float> boundingBoxOfCommand(const StoredCommand::Command& cmd, const glm::mat4& transform);

    void clear() {
        mCommands.clear();
        mOpaqueRects.clear();
        mClipStack.clear();
        mClipRawStack.clear();
        mClipPushedMask.clear();
        mCurrentClipRect = { {-1e6, -1e6}, {1e6, 1e6} };
        mMaskStack.clear();
        mCurrentSegmentStart = 0;
    }

    void optimize();

    /**
     * @brief Recorded commands; after optimize(), the batched ones in the order they are drawn.
     */
    [[nodiscard]]
    const AVector<StoredCommand>& commands() const noexcept {
        return mCommands;
    }

    void draw(IRendererBackend& renderer, const _<ITexture>& windowTarget);

private:
    void reorderAndBatch();
    void computeOverlaps();

    void resolvePhysicalMasks(IRendererBackend& renderer);
    void resolvePasses(IRendererBackend& renderer, const _<ITexture>& windowTarget);

    AVector<StoredCommand> mCommands;
    AVector<ARect<float>> mOpaqueRects;

    // State tracking during add
    AVector<ARect<float>> mClipStack;
    /// for each mClipStack entry: the rect pushed (not intersected with the enclosing ones)
    AVector<ARect<float>> mClipRawStack;
    /// for each mClipStack entry: whether its push also pushed to mMaskStack
    AVector<char> mClipPushedMask;
    ARect<float> mCurrentClipRect = { {-1e6, -1e6}, {1e6, 1e6} };
    AVector<LogicalMask> mMaskStack;
    size_t mCurrentSegmentStart = 0;
    AVector<RenderPass> mPasses;
};
