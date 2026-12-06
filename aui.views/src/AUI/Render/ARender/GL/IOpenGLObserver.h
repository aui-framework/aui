/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <AUI/Common/SharedPtr.h>
#include <AUI/Views.h>
#include <glm/glm.hpp>

namespace gl {

/**
 * @brief Watches the OpenGL context and the frames of AUI's OpenGL renderer.
 * @details
 * Lets development tools (the frame capture of aui.dev_extras) hook into rendering without carrying their code in every
 * application. There is one observer per process; none by default.
 */
class API_AUI_VIEWS IOpenGLObserver {
public:
    virtual ~IOpenGLObserver() = default;

    /**
     * @brief glad has loaded the functions of a context; the renderer is about to create its objects.
     */
    virtual void onContextCreated() = 0;

    /**
     * @brief A frame begins.
     * @param framebufferSize size of the default framebuffer in pixels.
     */
    virtual void onFrameBegin(glm::uvec2 framebufferSize) = 0;

    /**
     * @brief The frame is in the default framebuffer, right before the swap.
     */
    virtual void onFrameEnd() = 0;

    /**
     * @brief Whether the renderer should mark its passes and commands with GL debug groups now.
     */
    virtual bool wantsDebugGroups() const noexcept { return false; }

    /**
     * @brief A function for GL code that loads GL itself (regfx) to call instead of the driver's one.
     * @details
     * Such code bypasses AUI's glad pointers, so the observer would not see its calls. The returned function calls the
     * glad pointer of `name`. Null: use the driver's function.
     */
    virtual void* forwarder(const char* name) noexcept { return nullptr; }

    /**
     * @brief The observer of the process; null if there is none.
     */
    static const _<IOpenGLObserver>& current() noexcept;

    /**
     * @brief Sets the observer of the process. Call from the UI thread.
     */
    static void setCurrent(_<IOpenGLObserver> observer);
};

}   // namespace gl
