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

#include <AUI/Common/AVector.h>
#include <variant>
#include "AUI/Reflect/AEnumerate.h"



AUI_ENUM_FLAG(ARenderContextFlags) {
    DEFAULT = 0b0,

    /**
     * @brief Controls AUI's smooth window resize feature. If set to false, window's would resize dirty, however,
     * performance is increased by 10-50% especially in games.
     */
    NO_SMOOTH = 0b1,

    /**
     * @brief Disables vsync, causing the machine render as frequently as possible.
     */
    NO_VSYNC = 0b10,
};

/**
 * @brief Defines rendering API priority and options for your application.
 * @ingroup views
 * @details
 * By default, AUI uses the following settings:
 * ```cpp
 * ARenderingContextOptions::set({
 *    OpenGL {},
 *    Software {},
 * });
 * ```
 * You may call this before initializating windows in order to define your own settings and priorities.
 *
 * The priority can be overridden by `--aui-renderer=GRAPHICS_API` argument passed to your application.
 */
struct API_AUI_VIEWS ARenderingContextOptions {
    struct DirectX11 {
        int majorVersion;
    };

    struct OpenGL {
        int majorVersion = 2, minorVersion = 0;

        enum class Profile {
            CORE,
            COMPAT
        } profile = Profile::CORE;
    };

    struct Software {};

    /**
     * @brief The regfx renderer (https://github.com/aui-framework/regfx), available if AUI is built with `AUI_REGFX`.
     * @details
     * regfx draws shapes analytically on the GPU, without `ADrawList` batching. Unlike `OpenGL`, it supports modern
     * graphics APIs.
     */
    struct Regfx {
        enum class Api {
            /**
             * @brief Direct3D 12 on Windows, Metal on macOS, Vulkan otherwise.
             */
            AUTO,
            VULKAN,
            D3D12,
            METAL,
            OPENGL,
            OPENGL_ES,
        } api = Api::AUTO;

        /**
         * @return AUTO resolved to the API native for the platform.
         */
        [[nodiscard]]
        API_AUI_VIEWS Api resolvedApi() const noexcept;
    };

    using InitializationVariant =  std::variant<DirectX11,
            OpenGL,
            Software,
            Regfx>;

    AVector<InitializationVariant> initializationOrder;

    ARenderContextFlags flags = ARenderContextFlags::DEFAULT;

    /**
     * @brief Renderer implementation.
     */
    enum class Renderer {
        /**
         * @brief ARender: ADrawList batching on top of OpenGL or the software rasterizer.
         */
        ARENDER,

        /**
         * @brief regfx (GPU analytic 2D vector renderer). Available if AUI is built with `AUI_REGFX`.
         */
        REGFX,
    };

    /**
     * @brief Graphics API to render with.
     */
    enum class GraphicsApi {
        /**
         * @brief The best choice of the renderer for the platform: for ARender, OpenGL and then software; for regfx,
         * Direct3D 12 on Windows, Metal on macOS, Vulkan elsewhere.
         */
        AUTO,
        OPENGL,        ///< ARender, regfx
        OPENGL_ES,     ///< regfx
        VULKAN,        ///< regfx
        D3D12,         ///< regfx
        METAL,         ///< regfx
        SOFTWARE,      ///< ARender
    };

    /**
     * @brief Selects the renderer and graphics API for the whole application.
     * @details
     * ```cpp
     * AUI_ENTRY {
     *     ARenderingContextOptions::selectRendering(ARenderingContextOptions::Renderer::REGFX,
     *                                               ARenderingContextOptions::GraphicsApi::VULKAN);
     *     // ...
     * ```
     * Call it once, before the first window is created. The selection is final: there is no fallback to another
     * renderer or graphics API (an unavailable one fails the window creation), and it applies to every window of
     * the application. Other [ARenderingContextOptions] fields (i.e., `flags`) are kept.
     *
     * With `GraphicsApi::AUTO` the order of the renderer is kept (ARender: OpenGL, then software).
     * @throws AException if the renderer doesn't support the graphics API, or is not built (see `AUI_REGFX`).
     */
    static void selectRendering(Renderer renderer, GraphicsApi api = GraphicsApi::AUTO);

    static void set(ARenderingContextOptions options) {
        inst() = std::move(options);
    }
    static const ARenderingContextOptions& get() noexcept {
        return inst();
    }

private:
    static ARenderingContextOptions& inst();
};

AUI_ENUM_VALUES(ARenderingContextOptions::OpenGL::Profile,
                ARenderingContextOptions::OpenGL::Profile::CORE,
                ARenderingContextOptions::OpenGL::Profile::COMPAT)
