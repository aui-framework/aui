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

#include <AUI/Platform/AEmbedContext.h>
#include <AUI/GL/Loader.h>

/**
 * @brief Embed AUI into OpenGL rendering context
 * @details
 * AUI draws with regfx (AUI has to be built with `AUI_REGFX`) over what the bound framebuffer holds. The context has
 * to be OpenGL 3.3+ or OpenGL ES 3.0+.
 */
class API_AUI_VIEWS AGLEmbedContext: public AEmbedContext {
public:
    AGLEmbedContext();
    ~AGLEmbedContext() override;

    /**
     * @brief Creates the UI surface. Call once, with the host's context current, before setContainer.
     * @param loader resolves GL functions of the context, i.e., SDL_GL_GetProcAddress
     * @throws AException if regfx can't use the context.
     */
    void init(gl::LoadProc loader);

    /**
     * @brief Draws the UI to the bound framebuffer.
     */
    void render();

    /**
     * @brief Unbinds what AUI may have left bound; called by render().
     */
    void resetGLState();
};


