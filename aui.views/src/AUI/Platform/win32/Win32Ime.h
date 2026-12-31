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

#include <AUI/Platform/AImeConnection.h>
#include <Windows.h>

namespace aui::win32::ime {

/**
 * @brief IMM32 adapter of an input method connection: keeps the native candidate window at the editor's caret.
 * @details The window procedure passes the composition to the connection with [aui::win32::ime::handleComposition];
 * the editor draws it.
 */
_unique<AImeConnection::IServer> createServer(HWND window);

/**
 * @brief Passes WM_IME_COMPOSITION to the connection.
 * @details Commits any result, then refreshes the preedit for changes to its text, cursor or attributes.
 * A message without any GCS flags cancels the composition and clears the preedit.
 */
void handleComposition(HWND window, AImeConnection& connection, LPARAM changes);

}   // namespace aui::win32::ime
