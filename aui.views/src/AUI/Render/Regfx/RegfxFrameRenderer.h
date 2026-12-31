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
     * @param overContent blend the frame over the target instead of replacing its contents (embedding)
     */
    void end(const regfx::Arc<regfx::Texture>& target, bool flipY = false, bool overContent = false);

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
     * @details
     * Can be called in the middle of a frame (an aui-remote request pumped from inside the current frame, i.e., from
     * engine::Window::onDrawWindow): whatever is recorded by then is rendered first, so the result is a complete
     * picture (the GL callbacks of the frame included), not a half-drawn target.
     */
    [[nodiscard]]
    AImage screenshot();

private:
    /**
     * @brief Reads the window texture back with OpenGL (OpenGL, OpenGL ES only).
     */
    [[nodiscard]]
    AImage glReadback() const;

    /**
     * @brief Runs a callback of ACanvas::enqueueGlCallback (OpenGL, OpenGL ES only).
     * @param canvas canvas the callback was recorded on: the window's one or the one of an offscreen pass
     * @param target render target of `canvas`
     * @details
     * What is recorded so far is rendered and submitted first; the callback then draws with raw OpenGL calls right
     * to `target` (a framebuffer of it is bound, viewport and scissor box set), over the rendered part. For the time of
     * the callback, the projection of the backend maps the pixels of `target`.
     */
    void runGlCallback(
        RegfxCanvas& canvas, RegfxTexture& target, const std::function<void(const glm::mat4& transform)>& callback,
        const glm::mat4& transform, std::optional<glm::vec4> clipBox);

    /// OpenGL or OpenGL ES device: frames are reported to gl::IOpenGLObserver (frame capture)
    bool mGl = false;
    /// true between begin() and end(): screenshot() renders the recorded part before reading back
    bool mFrameOpen = false;
    unsigned mGlFramebuffer = 0;
    unsigned mGlFramebufferTexture = 0;
    _<RegfxRuntime> mRuntime;
    _<RegfxBackend> mBackend;
    RegfxCanvas mCanvas;
    AUIRenderer mRenderer;
    _<RegfxTexture> mWindowTarget;
    regfx::Canvas mPresentCanvas;
};
