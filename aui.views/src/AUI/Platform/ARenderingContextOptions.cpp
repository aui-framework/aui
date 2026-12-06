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

ARenderingContextOptions::Regfx::Api ARenderingContextOptions::Regfx::resolvedApi() const noexcept {
    if (api != Api::AUTO) {
        return api;
    }
#if AUI_PLATFORM_WIN
    return Api::D3D12;
#elif AUI_PLATFORM_MACOS
    return Api::METAL;
#else
    return Api::VULKAN;
#endif
}

ARenderingContextOptions& ARenderingContextOptions::inst() {
    static ARenderingContextOptions o = getenv("NO_REGFX") ? ARenderingContextOptions { { OpenGL {}, Software {} } } : ARenderingContextOptions {
        {
#if AUI_REGFX
            Regfx {},
#endif
            OpenGL {},
            Software {},
        },
    };
    return o;
}
