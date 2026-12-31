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

#include <AUI/Render/ITexture.h>
#include <AUI/Common/SharedPtr.h>
#include <regfx/image.hpp>
#include "RegfxRuntime.h"

/**
 * @brief ITexture of the regfx renderer.
 * @details
 * There are two kinds of textures:
 * - uploaded ones (the default). The pixels are kept as a regfx raster image, which regfx uploads to the GPU
 *   by itself when it's first drawn.
 * - render targets (see RegfxBackend::beginOffscreen and RegfxTexture::wrap). They own a GPU texture.
 *
 * Both have the first row at the top, unlike the OpenGL backend: UV coordinates are used as is.
 */
class RegfxTexture : public ITexture {
public:
    RegfxTexture(_<RegfxRuntime> runtime, glm::u32vec2 size, APixelFormat format, TextureFilter filter);

    /**
     * @brief Allocates a GPU texture so the texture can be rendered to. Does nothing if it's already done.
     * @details
     * Previously uploaded pixels are dropped.
     */
    void makeRenderTarget();

    ~RegfxTexture() override;

    void upload(AImageView image) override;

    [[nodiscard]]
    glm::u32vec2 getSize() const override {
        return mSize;
    }

    [[nodiscard]]
    APixelFormat getFormat() const override {
        return mFormat;
    }

    [[nodiscard]]
    TextureFilter filter() const noexcept {
        return mFilter;
    }

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @return what to draw the texture with. Null if nothing was uploaded yet.
     */
    [[nodiscard]]
    const regfx::Arc<regfx::Image>& image() const noexcept {
        return mImage;
    }

    /**
     * @return true if the rows of the render target are stored bottom-up (OpenGL), so sampling it needs a flip
     */
    [[nodiscard]]
    bool isBottomUp() const noexcept;

    /**
     * @return GPU texture. Valid for render targets only.
     */
    [[nodiscard]]
    const regfx::Arc<regfx::Texture>& renderTarget() const noexcept {
        return mTarget;
    }

    /**
     * @brief Reads the pixels of the texture back to the CPU. Waits for the GPU.
     * @return an image of the texture's size (RGBA8 or R8); empty on failure.
     */
    [[nodiscard]]
    AImage readback() const;

    /**
     * @return the uploaded pixels, kept while `aui::isCanvasRecordingEnabled`; null otherwise
     */
    [[nodiscard]]
    const _<AImage>& uploaded() const noexcept {
        return mUploaded;
    }

private:
    _<RegfxRuntime> mRuntime;
    glm::u32vec2 mSize;
    APixelFormat mFormat;
    TextureFilter mFilter;
    regfx::Arc<regfx::Image> mImage;
    _<AImage> mUploaded;
    regfx::Arc<regfx::Texture> mTarget;
};
