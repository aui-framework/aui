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

#include <AUI/Render/ARender/AUIRenderer.h>
#include "RegfxBackend.h"
#include "RegfxCanvas.h"
#include "RegfxRuntime.h"

/**
 * @brief The frame logic of the regfx renderer, independent of the graphics API and the window system.
 * @details
 * The window is drawn into an intermediate texture (supports screenshots, and the origin of the output is always the
 * same), which is then copied to the image of the swapchain / the default framebuffer given by the platform code.
 *
 * ```cpp
 * frame.begin(window.getSize());
 * // ... AUI draws to frame.canvas() ...
 * frame.end(swapchainImage);   // submits
 * // present
 * ```
 */
class RegfxFrameRenderer {
public:
    explicit RegfxFrameRenderer(_<RegfxRuntime> runtime);
    ~RegfxFrameRenderer();

    void begin(glm::uvec2 size);

    /**
     * @param target where to copy the frame to; can be null (the frame is rendered and dropped)
     * @param flipY the origin of the target is the bottom left corner (OpenGL default framebuffer)
     */
    void end(const regfx::Arc<regfx::Texture>& target, bool flipY = false);

    [[nodiscard]]
    RegfxCanvas& canvas() noexcept {
        return mCanvas;
    }

    [[nodiscard]]
    IRenderer& renderer() noexcept {
        return mRenderer;
    }

    [[nodiscard]]
    RegfxBackend& backend() noexcept {
        return *mBackend;
    }

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @return the contents of the last frame; empty if the device can't read textures back
     */
    [[nodiscard]]
    AImage screenshot() const;

private:
    _<RegfxRuntime> mRuntime;
    _<RegfxBackend> mBackend;
    RegfxCanvas mCanvas;
    AUIRenderer mRenderer;
    _<RegfxTexture> mWindowTarget;
    regfx::Canvas mPresentCanvas;
    regfx::Arc<regfx::CommandBuffer> mCommandBuffer;
};
