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


#include <AUI/Render/ACanvasRecording.h>
#include "RegfxTexture.h"

#include <AUI/Common/AException.h>
#include <AUI/Logging/ALogger.h>
#include <algorithm>
#include <cstring>

static const ALogCategory LOG_TAG { "RegfxTexture" };

namespace {

regfx::PixelFormat toRegfxFormat(APixelFormat format) {
    switch (format) {
        case APixelFormat::R8_UNORM:
            return regfx::PixelFormat::R8Unorm;
        case APixelFormat::B8G8R8A8_UNORM:
            return regfx::PixelFormat::B8G8R8A8Unorm;
        default:
            return regfx::PixelFormat::R8G8B8A8Unorm;
    }
}

}   // namespace

RegfxTexture::RegfxTexture(_<RegfxRuntime> runtime, glm::u32vec2 size, APixelFormat format, TextureFilter filter)
  : mRuntime(std::move(runtime)), mSize(glm::max(size, glm::u32vec2(1))), mFormat(format), mFilter(filter) {
    // see ADrawList: UVs of regfx textures are not flipped
    mOrigin = TextureOrigin::TOP_LEFT;
}

RegfxTexture::~RegfxTexture() {
    // a view may be destroyed at any time, i.e., after its window is closed
    auto scope = mRuntime->contextScope();
    mImage = nullptr;
    mTarget = nullptr;
}

bool RegfxTexture::isBottomUp() const noexcept {
    const auto type = mRuntime->device().getBackendType();
    return type == regfx::BackendType::OpenGL || type == regfx::BackendType::OpenGLES;
}

void RegfxTexture::makeRenderTarget() {
    if (mTarget) {
        return;
    }
    regfx::TextureDesc desc;
    desc.size = { mSize.x, mSize.y };
    desc.pixel_format = toRegfxFormat(mFormat);
    desc.usage = regfx::RG_TEXTURE_USAGE_SHADER_READ | regfx::RG_TEXTURE_USAGE_RENDER_TARGET;
    desc.label = "AUI render target";
    mTarget = mRuntime->device().createTexture(std::move(desc));
    if (!mTarget) {
        throw AException("regfx: unable to create a render target {}x{}"_format(mSize.x, mSize.y));
    }
    mImage = regfx::Image::MakeFromTexture(mTarget, regfx::AlphaType::Premul);
}

void RegfxTexture::upload(AImageView image) {
    if (image.width() == 0 || image.height() == 0) {
        return;
    }

    const auto width = image.width();
    const auto height = image.height();

    regfx::ImageInfo info;
    info.width = width;
    info.height = height;
    info.alpha_type = regfx::AlphaType::Unpremul;

    // tightly packed pixels
    std::vector<uint8_t> pixels;
    const auto bpp = image.bytesPerPixel();
    const auto stride = image.stride();
    const auto* src = reinterpret_cast<const uint8_t*>(image.buffer().data());
    auto rows = [&](size_t outBpp, auto&& convertRow) {
        pixels.resize(size_t(width) * height * outBpp);
        for (unsigned y = 0; y < height; ++y) {
            convertRow(src + y * stride, pixels.data() + y * width * outBpp);
        }
    };

    switch (image.format()) {
        case APixelFormat::R8_UNORM:
            info.color_type = regfx::ColorType::Alpha8;
            info.alpha_type = regfx::AlphaType::Premul;
            rows(1, [&](const uint8_t* in, uint8_t* out) { std::memcpy(out, in, width); });
            break;
        case APixelFormat::R8G8B8A8_UNORM:
            info.color_type = regfx::ColorType::RGBA8888;
            rows(4, [&](const uint8_t* in, uint8_t* out) { std::memcpy(out, in, size_t(width) * 4); });
            break;
        case APixelFormat::B8G8R8A8_UNORM:
            info.color_type = regfx::ColorType::BGRA8888;
            rows(4, [&](const uint8_t* in, uint8_t* out) { std::memcpy(out, in, size_t(width) * 4); });
            break;
        case APixelFormat::R8G8B8_UNORM:
            info.color_type = regfx::ColorType::RGB888;
            info.alpha_type = regfx::AlphaType::Opaque;
            rows(3, [&](const uint8_t* in, uint8_t* out) { std::memcpy(out, in, size_t(width) * 3); });
            break;
        case APixelFormat::R8G8_UNORM:
            // luminance + alpha is not supported by regfx: expand to RGBA
            info.color_type = regfx::ColorType::RGBA8888;
            rows(4, [&](const uint8_t* in, uint8_t* out) {
                for (unsigned x = 0; x < width; ++x) {
                    out[x * 4 + 0] = out[x * 4 + 1] = out[x * 4 + 2] = in[x * 2];
                    out[x * 4 + 3] = in[x * 2 + 1];
                }
            });
            break;
        default:
            aui::logger().warn(LOG_TAG) << "unsupported pixel format of an uploaded image; skipped";
            return;
    }
    (void)bpp;

    if (mTarget) {
        // a render target is uploaded with the raw pixels (RGBA8 / R8 only)
        if (image.format() != mFormat) {
            aui::logger().warn(LOG_TAG) << "uploading an image of a different format to a render target; skipped";
            return;
        }
        mRuntime->context().uploadTexture(mTarget.get(), regfx::ByteView(pixels.data(), pixels.size()));
        return;
    }

    mSize = { width, height };
    mUploaded = aui::isCanvasRecordingEnabled() ? _new<AImage>(image) : nullptr;
    regfx::ImageOptions options;
    options.label = "AUI texture";
    mImage = regfx::Image::MakeRaster(info, std::move(pixels), options);
}

AImage RegfxTexture::readback() const {
    regfx::Arc<regfx::Texture> gpu = mTarget;
    if (!gpu && mImage) {
        gpu = mImage->peekTexture();
    }
    if (!gpu) {
        return {};
    }
    // the frames are queued: the texture may still be drawn to
    mRuntime->waitIdle();
    regfx::TextureReadback result;
    std::string error;
    if (!mRuntime->device().readTexture(gpu, &result, &error)) {
        aui::logger().warn(LOG_TAG) << "readback failed: " << AString::fromUtf8(error);
        return {};
    }

    const glm::uvec2 size{ result.size.width, result.size.height };
    switch (result.pixel_format) {
        case regfx::PixelFormat::R8Unorm: {
            AByteBuffer data(size_t(size.x) * size.y);
            for (unsigned y = 0; y < size.y; ++y) {
                std::memcpy(data.data() + size_t(y) * size.x, result.pixels.data() + y * result.row_bytes, size.x);
            }
            data.setSize(size_t(size.x) * size.y);
            return AImage(std::move(data), size, APixelFormat::R8_UNORM);
        }
        case regfx::PixelFormat::R8G8B8A8Unorm:
        case regfx::PixelFormat::R8G8B8A8UnormSrgb:
        case regfx::PixelFormat::B8G8R8A8Unorm:
        case regfx::PixelFormat::B8G8R8A8UnormSrgb: {
            const bool bgra = result.pixel_format == regfx::PixelFormat::B8G8R8A8Unorm ||
                              result.pixel_format == regfx::PixelFormat::B8G8R8A8UnormSrgb;
            AByteBuffer data(size_t(size.x) * size.y * 4);
            for (unsigned y = 0; y < size.y; ++y) {
                const uint8_t* in = result.pixels.data() + y * result.row_bytes;
                uint8_t* out = reinterpret_cast<uint8_t*>(data.data()) + size_t(y) * size.x * 4;
                for (unsigned x = 0; x < size.x; ++x) {
                    out[x * 4 + 0] = in[x * 4 + (bgra ? 2 : 0)];
                    out[x * 4 + 1] = in[x * 4 + 1];
                    out[x * 4 + 2] = in[x * 4 + (bgra ? 0 : 2)];
                    out[x * 4 + 3] = in[x * 4 + 3];
                }
            }
            data.setSize(size_t(size.x) * size.y * 4);
            return AImage(std::move(data), size, APixelFormat::R8G8B8A8_UNORM);
        }
        default:
            aui::logger().warn(LOG_TAG) << "readback: unsupported format";
            return {};
    }
}
