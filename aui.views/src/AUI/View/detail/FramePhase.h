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

/**
 * Layout and rendering depths on the UI thread. Native caret updates wait until both phases have ended.
 *
 * These are namespace-scope variables rather than static members of AView: MSVC rejects thread_local data in a
 * dllexport class (C2492). They are internal to aui.views and not exported.
 */
namespace aui::view::detail {
extern thread_local unsigned layoutDepth;
extern thread_local unsigned renderingDepth;
}   // namespace aui::view::detail
