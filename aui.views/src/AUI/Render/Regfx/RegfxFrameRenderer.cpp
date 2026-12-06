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


#include "RegfxFrameRenderer.h"

#include <AUI/Logging/ALogger.h>

static constexpr auto LOG_TAG = "RegfxFrameRenderer";

namespace {
// all windows share a backend (and thus the font atlases and mask textures)
_<RegfxBackend> sharedBackend(const _<RegfxRuntime>& runtime) {
    static _weak<RegfxBackend> weak;
    if (auto b = weak.lock(); b && b->runtime() == runtime) {
        return b;
    }
    auto b = _new<RegfxBackend>(runtime);
    weak = b;
    return b;
}
}   // namespace

RegfxFrameRenderer::RegfxFrameRenderer(_<RegfxRuntime> runtime)
  : mRuntime(std::move(runtime)), mBackend(sharedBackend(mRuntime)), mCanvas(*mBackend, mRuntime),
    mRenderer(mCanvas, *mBackend) {
    mPresentCanvas.setContext(&mRuntime->context());
    mCommandBuffer = mRuntime->device().createCommandBuffer();
}

RegfxFrameRenderer::~RegfxFrameRenderer() = default;

void RegfxFrameRenderer::begin(glm::uvec2 size) {
    size = glm::max(size, glm::uvec2(1));
    if (!mWindowTarget || mWindowTarget->getSize() != size) {
        auto target = _new<RegfxTexture>(mRuntime, size, APixelFormat::R8G8B8A8_UNORM, TextureFilter::LINEAR);
        target->makeRenderTarget();
        mWindowTarget = std::move(target);
    }
    mCanvas.begin(mWindowTarget->renderTarget());
}

void RegfxFrameRenderer::end(const regfx::Arc<regfx::Texture>& target, bool flipY) {
    mCommandBuffer->reset();
    mCommandBuffer->begin();
    mBackend->encodeOffscreen(*mCommandBuffer);
    mCanvas.encode(*mCommandBuffer);

    if (target && mWindowTarget) {
        const auto& desc = target->getDesc();
        mPresentCanvas.setSurface(target);
        if (flipY) {
            // the origin of an OpenGL default framebuffer is the bottom left corner
            mPresentCanvas.translate(0, float(desc.size.height));
            mPresentCanvas.scale(1, -1);
        }
        regfx::Paint paint;
        paint.blend_mode = regfx::BlendMode::Src;
        mPresentCanvas.drawImageRect(
            mWindowTarget->image(),
            regfx::Rect::MakeXYWH(0, 0, float(desc.size.width), float(desc.size.height)), regfx::SamplingOptions::Linear(),
            &paint);
        mPresentCanvas.encodeCommands(mCommandBuffer.get());
        mPresentCanvas.reset();
    }
    mCommandBuffer->end();
    mRuntime->submit(*mCommandBuffer);
    mRuntime->endFrame();
}

AImage RegfxFrameRenderer::screenshot() const {
    if (!mWindowTarget) {
        return {};
    }
    return mWindowTarget->readback();
}
