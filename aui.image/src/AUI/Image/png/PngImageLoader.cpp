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
// Created by alex2 on 26.08.2020.
//

#include "PngImageLoader.h"
#include <AUI/Common/AByteBuffer.h>
#include <AUI/Common/AException.h>
#include <csetjmp>
#include <limits>
#include <memory>
#include <png.h>

namespace {
constexpr png_uint_32 MAX_PNG_DIMENSION = 1U << 24;

bool isSupportedLayout(png_uint_32 width, png_uint_32 height, unsigned channels, int bitDepth) noexcept {
    // Retain stb's source-component and signed-int output bounds. Only RGB(A)16 needed an RGBA16 raster;
    // grayscale expanded separately, so its allocation bound is the final RGBA8 size.
    return height <= (1U << 30) / width / channels &&
           height <= static_cast<unsigned>(std::numeric_limits<int>::max()) / width /
                         (bitDepth == 16 && channels >= 3 ? 8U : 4U);
}

struct PngReadDeleter {
    void operator()(png_structp png) const noexcept { png_destroy_read_struct(&png, nullptr, nullptr); }
};

struct PngInfoDeleter {
    png_structp png;

    void operator()(png_infop info) const noexcept { png_destroy_info_struct(png, &info); }
};

// readError and readMemory leave through png_longjmp, so they must not be noexcept: on Windows, longjmp unwinds the
// stack like an exception, and unwinding through a noexcept frame calls std::terminate.
void readError(png_structp png, png_const_charp) { png_longjmp(png, 1); }

struct PngReadState {
    explicit PngReadState(AByteBufferView source) : input(source) {}

    std::unique_ptr<png_struct, PngReadDeleter> png { png_create_read_struct(
        PNG_LIBPNG_VER_STRING, nullptr, readError, nullptr) };
    std::unique_ptr<png_info, PngInfoDeleter> info {
        png ? png_create_info_struct(png.get()) : nullptr, PngInfoDeleter { png.get() }
    };
    AByteBufferView input;
    size_t offset = 0;
    AByteBuffer pixels;
    png_uint_32 width = 0;
    png_uint_32 height = 0;
    int colorType = 0;
    int bitDepth = 0;
    bool transparency = false;
    png_size_t rowBytes = 0;
    int passes = 0;
    int pass = 0;
    png_uint_32 row = 0;
};

void readMemory(png_structp png, png_bytep output, png_size_t size) {
    auto* state = static_cast<PngReadState*>(png_get_io_ptr(png));
    if (size > state->input.size() - state->offset) {
        png_error(png, "truncated PNG");
    }
    std::memcpy(output, state->input.data() + state->offset, size);
    state->offset += size;
}

/**
 * Runs every libpng read call. libpng reports errors by longjmp back to the setjmp here. longjmp is only well-defined
 * when a throw to the same place would not destroy any automatic object, so this frame and the callbacks hold none;
 * all state lives in `state`. On Windows longjmp really does unwind like an exception.
 */
bool decode(PngReadState& state) {
    if (setjmp(png_jmpbuf(state.png.get()))) {
        return false;
    }
    png_set_read_fn(state.png.get(), &state, readMemory);
    // libpng otherwise treats an IEND CRC failure as a warning, despite IEND being a critical chunk.
    png_set_crc_action(state.png.get(), PNG_CRC_ERROR_QUIT, PNG_CRC_ERROR_QUIT);
    png_set_user_limits(state.png.get(), MAX_PNG_DIMENSION, MAX_PNG_DIMENSION);
    png_read_info(state.png.get(), state.info.get());
    state.width = png_get_image_width(state.png.get(), state.info.get());
    state.height = png_get_image_height(state.png.get(), state.info.get());
    state.colorType = png_get_color_type(state.png.get(), state.info.get());
    state.bitDepth = png_get_bit_depth(state.png.get(), state.info.get());
    state.transparency = png_get_valid(state.png.get(), state.info.get(), PNG_INFO_tRNS) != 0;
    if (!isSupportedLayout(
            state.width, state.height,
            state.colorType == PNG_COLOR_TYPE_PALETTE ? 4U : png_get_channels(state.png.get(), state.info.get()),
            state.bitDepth)) {
        return false;
    }

    // Match stb's RGBA8 samples: ignore color-space metadata and discard the low byte of 16-bit components.
    if (state.bitDepth == 16) {
        png_set_strip_16(state.png.get());
    }
    if (state.colorType == PNG_COLOR_TYPE_PALETTE) {
        png_set_palette_to_rgb(state.png.get());
    }
    if (state.colorType == PNG_COLOR_TYPE_GRAY && state.bitDepth < 8) {
        png_set_expand_gray_1_2_4_to_8(state.png.get());
    }
    if (state.transparency) {
        png_set_tRNS_to_alpha(state.png.get());
    }
    if (state.colorType == PNG_COLOR_TYPE_GRAY || state.colorType == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(state.png.get());
    }
    if ((state.colorType & PNG_COLOR_MASK_ALPHA) == 0 && !state.transparency) {
        png_set_add_alpha(state.png.get(), 255, PNG_FILLER_AFTER);
    }
    state.passes = png_set_interlace_handling(state.png.get());
    png_read_update_info(state.png.get(), state.info.get());
    state.rowBytes = png_get_rowbytes(state.png.get(), state.info.get());
    state.pixels.resize(state.rowBytes * state.height);
    for (state.pass = 0; state.pass < state.passes; ++state.pass) {
        for (state.row = 0; state.row < state.height; ++state.row) {
            png_read_row(
                state.png.get(), reinterpret_cast<png_bytep>(state.pixels.data() + state.row * state.rowBytes),
                nullptr);
        }
    }
    png_read_end(state.png.get(), state.info.get());
    return true;
}
}   // namespace

bool PngImageLoader::matches(AByteBufferView buffer) {
    return buffer.size() >= 8 && png_sig_cmp(reinterpret_cast<png_const_bytep>(buffer.data()), 0, 8) == 0;
}

_<AImage> PngImageLoader::getRasterImage(AByteBufferView buffer) {
    // All decoding state lives on the heap, so a libpng longjmp never skips construction or destruction of an object.
    const auto state = std::make_unique<PngReadState>(buffer);
    if (!state->png || !state->info || !decode(*state)) {
        return nullptr;
    }
    return _new<AImage>(std::move(state->pixels), glm::uvec2 { state->width, state->height }, APixelFormat::RGBA_BYTE);
}

void PngImageLoader::save(aui::no_escape<IOutputStream> outputStream, AImageView image) {
    png_image png {};
    const std::unique_ptr<png_image, decltype(&png_image_free)> owner(&png, png_image_free);
    png.version = PNG_IMAGE_VERSION;
    png.width = image.width();
    png.height = image.height();
    switch (image.format()) {
        case APixelFormat::R | APixelFormat::BYTE:
            png.format = PNG_FORMAT_GRAY;
            break;
        case APixelFormat::RG | APixelFormat::BYTE:
            png.format = PNG_FORMAT_GA;
            break;
        case APixelFormat::RGB_BYTE:
            png.format = PNG_FORMAT_RGB;
            break;
        case APixelFormat::RGBA_BYTE:
            png.format = PNG_FORMAT_RGBA;
            break;
        case APixelFormat::BGRA | APixelFormat::BYTE:
            png.format = PNG_FORMAT_BGRA;
            break;
        case APixelFormat::ARGB | APixelFormat::BYTE:
            png.format = PNG_FORMAT_ARGB;
            break;
        default:
            throw AException("unsupported PNG pixel format");
    }
    if (image.stride() > std::numeric_limits<png_int_32>::max()) {
        throw AException("PNG row stride is too large");
    }

    // Reserve the documented upper bound to compress once, rather than encoding once to measure and again to write.
    png_alloc_size_t size = PNG_IMAGE_PNG_SIZE_MAX(png);
    AByteBuffer encoded;
    encoded.resize(size);
    if (!png_image_write_to_memory(
            &png, encoded.data(), &size, 0, image.data(), static_cast<png_int_32>(image.stride()), nullptr)) {
        throw AException(AString("could not encode PNG: ") + png.message);
    }
    outputStream->write(encoded.data(), size);
}
