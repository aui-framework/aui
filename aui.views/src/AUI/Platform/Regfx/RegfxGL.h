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

#include <glm/glm.hpp>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Render/Regfx/RegfxRuntime.h>

/**
 * @brief OpenGL / OpenGL ES device shared by windows (see RegfxRuntime).
 * @details
 * Platform code creates and makes current a GL context (core profile 3.3+ or ES 3.0+), and then calls make().
 * The context must stay current while frames are rendered.
 */
class RegfxGLPresenter {
public:
    using LoadProc = void* (*)(const char* name);

    /**
     * @param loader resolves GL functions (glXGetProcAddress, wglGetProcAddress, ...) of the current context
     * @throws AException if regfx can't use the context
     */
    static _unique<RegfxGLPresenter> make(LoadProc loader, RegfxRuntime::ContextScope contextScope = nullptr);

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @return the framebuffer to present to, the default one of the current drawable unless specified
     */
    regfx::Arc<regfx::Texture> acquire(glm::uvec2 size, unsigned framebuffer = 0);

    [[nodiscard]]
    bool isES() const noexcept {
        return mEs;
    }

private:
    RegfxGLPresenter() = default;
    _<RegfxRuntime> mRuntime;
    bool mEs = false;
};
