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
#include "AUI/Image/AImage.h"
#include "AUI/Image/AImageLoaderRegistry.h"

/**
 * @defgroup image aui::image
 * @brief aui::image is image processing library.
 * @details
 *
 * Load an image from disk and read its pixel dimensions.
 *
 * ```cpp
 * #include <AUI/AImage.h>
 *
 * glm::uvec2 imageDimensions(const APath& path) {
 *     auto image = AImage::fromFile(path);
 *     return image ? image->size() : glm::uvec2 {};
 * }
 * ```
 */
