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

#include <AUI/Platform/SoftwareRenderingContext.h>
#include <AUI/Render/ARender/IRendererBackend.h>
#include "AUI/Common/AByteBufferView.h"
#include "AUI/Common/AByteBuffer.h"
#include "AUI/Image/AImage.h"
#include "AUI/Image/APixelFormat.h"
#include "AUI/Render/ARender/Software/SoftwareRenderer.h"
#include <AUI/Render/ARender/ADisplayListCanvas.hpp>
#include <AUI/Render/ARender/AUIRenderer.h>

SoftwareRenderingContext::SoftwareRenderingContext() {}

SoftwareRenderingContext::~SoftwareRenderingContext() {
    if (mBitmapBlob) {
        free(mBitmapBlob);
        mBitmapBlob = nullptr;
    }
}

IRendererBackend& SoftwareRenderingContext::backend() {
    return *mRenderer;
}

void SoftwareRenderingContext::init(const Init& init) {
    mRenderer = _new<SoftwareRenderer>();
    mCanvas = std::make_unique<ADisplayListCanvas>(mDrawList, *mRenderer);

    mRendererWrapper = std::make_unique<AUIRenderer>(*mCanvas, *mRenderer);
}

void SoftwareRenderingContext::beginPaint(ASurface &window) {
    mDrawList.clear();
    if (!mRenderer) return;
    mWindowTarget = mRenderer->createFramebufferWrapper(mBitmapSize, { mBitmapBlob, mBitmapSize.x * mBitmapSize.y * 4 });
}

void SoftwareRenderingContext::endPaint(ASurface &window) {
    mDrawList.optimize();
    mDrawList.draw(*mRenderer, mWindowTarget);
    mDrawList.clear();
    CommonRenderingContext::endPaint(window);
}

void SoftwareRenderingContext::beginResize(ASurface &window) {}


void SoftwareRenderingContext::endResize(ASurface &window) { reallocate(window); }

void SoftwareRenderingContext::reallocate(const ASurface &window) {
    mBitmapSize = window.getSize();
    reallocate();
}

void SoftwareRenderingContext::reallocate() {
    if (mBitmapBlob) {
        free(mBitmapBlob);
    }
    mBitmapBlob = static_cast<uint8_t *>(malloc(mBitmapSize.x * mBitmapSize.y * 4));
    memset(mBitmapBlob, 0, mBitmapSize.x * mBitmapSize.y * 4);
}

AImage SoftwareRenderingContext::makeScreenshot() {
    return mRenderer->readback(mWindowTarget).convert(APixelFormat::R8G8B8A8_UNORM);
}
