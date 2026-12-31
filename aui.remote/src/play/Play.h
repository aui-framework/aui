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

#include <AUI/Common/AOptional.h>
#include <AUI/Common/AStringVector.h>

namespace aui_remote::play {

/**
 * @brief `aui-remote play <folder.canvastrace>`: draws a captured frame (see `aui::canvastrace`).
 * @return nothing if the arguments are not of `play`; the exit code of AUI_ENTRY otherwise (0 keeps running while the
 * window is open)
 */
AOptional<int> tryRun(const AStringVector& args);

}   // namespace aui_remote::play
