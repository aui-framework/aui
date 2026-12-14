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


#include "AWindowNativePtr.h"
#include "IRenderingContext.h"
#include <AUI/Common/AString.h>
#include <AUI/Image/AImage.h>

class ASurface;
class AWindow;
class IRenderer;
class IRendererBackend;
class ACanvas;

/**
 * @brief Glue between AWindow and IRenderer.
 * @details
 * IRenderingContext is linker object between AWindow and IRenderer, that exposes IRenderer to the client code in order
 * to draw.
 *
 * Unlike IRenderer, each AWindow has it's own instance of IRenderingContext, thus it can be used to carry
 * platform-specific and window-specific objects, like handles and framebuffers.
 *
 * @sa IRenderer
 */
class API_AUI_VIEWS IRenderingContext {
public:
    struct API_AUI_VIEWS Init {
        AWindow& window;
        AString name;
        int width = 0;
        int height = 0;

        /**
         * @brief Whether this is a popup window (dropdown, context menu); see AWindow::isPopup.
         */
        bool popup = false;

        /**
         * @brief Parent window. Other creation parameters (decoration, modality, etc.) are available via
         *        AWindow::init of `window`.
         */
        AWindow* parent = nullptr;

        void setRenderingContext(_unique<IRenderingContext>&& context) const;
    };

    virtual ~IRenderingContext() = default;
    virtual void destroyNativeWindow(ASurface& window) = 0;

    /**
     * @brief Captures what the window currently shows.
     * @return RGBA image of the window's size in pixels, top row first; empty image if the context can't capture.
     * @details
     * Call it from the UI thread, between frames.
     */
    virtual AImage makeScreenshot() = 0;

    virtual void beginPaint(ASurface& window) = 0;
    virtual void endPaint(ASurface& window) = 0;
    virtual void beginResize(ASurface& window) = 0;
    virtual void endResize(ASurface& window) = 0;

    /**
     * @brief Human-readable name of the renderer and graphics API drawing this window, i.e., "ARender / OpenGL",
     * "regfx / Vulkan".
     * @details
     * Logged when a window is created.
     */
    [[nodiscard]] virtual AString rendererName() const {
        return "unknown";
    }

    virtual IRenderer& renderer() = 0;
    virtual IRendererBackend& backend() = 0;
    virtual ACanvas& canvas() = 0;


    /**
     * @brief Reports whether VSync control is supported.
     * @details
     * The value only updates during the context's init, so it's sufficient to check it once
     * before using the VSync control interface.
     */
    [[nodiscard]] virtual bool isVsyncSupported() const noexcept {
        return false;
    }
    /**
     * @brief Reports the latest recorded swap interval state.
     * @return the last OpenGL reported value, not the requested state. See [IRenderingContext::setSwapInterval()] for more clarity.
     * @throws [AException] if VSync control is unsupported. See [IRenderingContext::isVsyncSupported()].
     */
    [[nodiscard]] virtual int swapInterval() const {
        throw AException("VSync is unsupported for this rendering context");
    }
    /**
     * @brief Requests swap interval to be changed.
     * @param interval should be >=0, as adaptive VSync is unsupported.
     * @throws [AException] if VSync control is unsupported. See [IRenderingContext::isVsyncSupported()].
     * @details
     * Each window applies the request at the start of its next frame. Until then,
     * [IRenderingContext::swapInterval()] would return the old state before that.
     * The requested swap interval is shared by all windows using the same rendering backend.
     */
    virtual void setSwapInterval(int interval) {
        throw AException("VSync is unsupported for this rendering context");
    }
};
