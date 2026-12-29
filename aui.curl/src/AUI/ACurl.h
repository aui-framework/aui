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
 * @defgroup curl aui::curl
 * @brief aui::curl is a http(s)/ftp driver based on cURL.
 * @details
 *
 * Fetch a URL from a worker thread and return the response for inspection.
 *
 * ```cpp
 * #include <AUI/Curl/ACurl.h>
 *
 * ACurl::Response fetchPage(AString url) {
 *     return ACurl::Builder(std::move(url)).runBlocking();
 * }
 * ```
 */
