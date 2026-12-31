// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <AUI/Views.h>

namespace gl {

using LoadProc = void* (*)(const char* name);

/**
 * @brief Loads the functions of <AUI/GL/gl.h> from the current context.
 * @param es the context is OpenGL ES
 */
API_AUI_VIEWS void load(LoadProc loader, bool es = false);

/**
 * @brief Tells whether the current context is OpenGL ES: GLSL code picks its #version by it.
 */
API_AUI_VIEWS void setES(bool es);

[[nodiscard]]
API_AUI_VIEWS bool isES() noexcept;

}   // namespace gl
