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
#pragma warning(disable: 4251)

#include "AUI/api.h"

/**
 *@defgroup network aui::network
* @brief Provides raw network capabilities.
 * @details
 *
 * Construct an IPv4 endpoint for a local service.
 *
 * ```cpp
 * #include <AUI/Network/AInet4Address.h>
 *
 * AInet4Address localEndpoint() {
 *     return AInet4Address::fromString("127.0.0.1", 8080);
 * }
 * ```
*/
