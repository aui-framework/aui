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


#include "IImageLoader.h"

/**
 * @brief Loader backed by stb_image.
 * @details
 * aui.image keeps stb_image and stb_image_write to StbImageLoader.cpp, with internal linkage. Applications often carry
 * their own stb, built with other options (aui.image leaves PNG to libpng, for one); a shared stbi_load_from_memory
 * would resolve to either copy at link time.
 */
class StbImageLoader: public IImageLoader {
public:
    _<AImage> getRasterImage(AByteBufferView buffer) override;

protected:
    static void writeBmp(IOutputStream& output, AImageView image);
    static void writeJpg(IOutputStream& output, AImageView image, int quality);
};


