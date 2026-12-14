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

#include <memory>
#include <AUI/Platform/CommonRenderingContext.h>

/**
 * @brief regfx in a Cocoa window: Metal or OpenGL (core profile).
 * @note Not verified on hardware: written without access to macOS.
 */
std::unique_ptr<CommonRenderingContext> makeRegfxRenderingContextMacOS(ARenderingContextOptions::Regfx::Api api);
