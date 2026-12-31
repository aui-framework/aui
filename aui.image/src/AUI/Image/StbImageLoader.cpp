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

//
// Created by Alex2772 on 10/4/2022.
//

#include "StbImageLoader.h"

#include <AUI/IO/IOutputStream.h>
#include <AUI/Util/ARaiiHelper.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_PNG
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if AUI_COMPILER_CLANG || AUI_COMPILER_GCC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#include <stb_image_write.h>
#if AUI_COMPILER_CLANG || AUI_COMPILER_GCC
#pragma GCC diagnostic pop
#endif

namespace {
void writeToStream(void* context, void* data, int size) {
    static_cast<IOutputStream*>(context)->write(static_cast<const char*>(data), size);
}
}   // namespace

_<AImage> StbImageLoader::getRasterImage(AByteBufferView buffer) {
    int x, y, channels;
    if (stbi_uc* data = stbi_load_from_memory((const stbi_uc*) buffer.data(), buffer.size(),
                                              &x, &y, &channels, 4)) {
        ARaiiHelper dealloc = [&] { stbi_image_free(data); };
        channels = 4;
        APixelFormat format = APixelFormat::R8_UNORM;
        switch (channels) {
            case 3:
                format = APixelFormat::R8G8B8_UNORM;
                break;
            case 4:
                format = APixelFormat::R8G8B8A8_UNORM;
                break;
            default:
                AUI_ASSERT(0);
        }
        auto img = _new<AImage>(AByteBufferView(reinterpret_cast<const char*>(data), x * y * channels), glm::uvec2{x, y}, format);

        return img;
    }
    return nullptr;
}

void StbImageLoader::writeBmp(IOutputStream& output, AImageView image) {
    stbi_write_bmp_to_func(writeToStream, &output, image.width(), image.height(), image.bytesPerPixel(), image.data());
}

void StbImageLoader::writeJpg(IOutputStream& output, AImageView image, int quality) {
    image.convert<APixelFormat::R8G8B8_UNORM>([&](AFormattedImageView<APixelFormat::R8G8B8_UNORM> converted) {
        stbi_write_jpg_to_func(
            writeToStream, &output, converted.width(), converted.height(), converted.bytesPerPixel(),
            converted.data(), quality);
    });
}
