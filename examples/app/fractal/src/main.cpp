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

#include <AUI/Platform/Entry.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include "FractalWindow.h"

AUI_ENTRY {
    // FractalView draws with raw OpenGL into a framebuffer, so it needs ARender over OpenGL (not regfx)
    ARenderingContextOptions::selectRendering(
        ARenderingContextOptions::Renderer::ARENDER, ARenderingContextOptions::GraphicsApi::OPENGL);
    _new<FractalWindow>()->show();
    return 0;
}