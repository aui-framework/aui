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

//
// Created by Alex2772 on 6/20/2022.
//

#include "ARenderingContextOptions.h"

#include <AUI/Common/AException.h>

ARenderingContextOptions::Regfx::Api ARenderingContextOptions::Regfx::resolvedApi() const noexcept {
    if (api != Api::AUTO) {
        return api;
    }
#if AUI_PLATFORM_WIN
    return Api::D3D12;
#elif AUI_PLATFORM_MACOS
    return Api::METAL;
#elif AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN
    return Api::OPENGL_ES;
#else
    return Api::VULKAN;
#endif
}

void ARenderingContextOptions::selectRendering(Renderer renderer, GraphicsApi api) {
    AVector<InitializationVariant> order;
    switch (renderer) {
        case Renderer::ARENDER:
            if (api != GraphicsApi::AUTO && api != GraphicsApi::SOFTWARE) {
                throw AException("ARender supports software rendering only");
            }
            order = { Software {} };
            break;
        case Renderer::REGFX: {
#if AUI_REGFX
            Regfx regfx;
            switch (api) {
                case GraphicsApi::AUTO: break;
                case GraphicsApi::OPENGL: regfx.api = Regfx::Api::OPENGL; break;
                case GraphicsApi::OPENGL_ES: regfx.api = Regfx::Api::OPENGL_ES; break;
                case GraphicsApi::VULKAN: regfx.api = Regfx::Api::VULKAN; break;
                case GraphicsApi::D3D12: regfx.api = Regfx::Api::D3D12; break;
                case GraphicsApi::METAL: regfx.api = Regfx::Api::METAL; break;
                case GraphicsApi::SOFTWARE: throw AException("regfx doesn't support software rendering");
            }
            order = { regfx };
#else
            throw AException("regfx is not available: AUI is built without AUI_REGFX");
#endif
            break;
        }
    }
    inst().initializationOrder = std::move(order);
}

ARenderingContextOptions& ARenderingContextOptions::inst() {
    static ARenderingContextOptions o = {
        {
#if AUI_REGFX
            Regfx {},
#endif
            Software {},
        },
    };
    return o;
}
