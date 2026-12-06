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

#include "OpenGLRenderingContext.h"
#include <AUI/Render/ARender/GL/gl.h>
#include <AUI/Render/ARender/GL/IOpenGLObserver.h>
#include <AUI/Util/kAUI.h>

static constexpr auto LOG_TAG = "OpenGLRenderingContext";

OpenGLRenderingContext::OpenGLRenderingContext(const ARenderingContextOptions::OpenGL& config) : mConfig(config) {}

#if !AUI_PLATFORM_WIN && !AUI_PLATFORM_MACOS
void OpenGLRenderingContext::bindContext() {

}
#endif

void OpenGLRenderingContext::beginFramebuffer(glm::uvec2 windowSize) {
    if (const auto& observer = gl::IOpenGLObserver::current()) {
        observer->onFrameBegin(windowSize);
    }
    mViewportSize = windowSize;
    if (!mBackbufferTarget || mBackbufferTarget->getSize() != mViewportSize) {
        mBackbufferTarget = mRenderer->createFramebufferWrapper(gl::Framebuffer::DEFAULT_FB, mViewportSize);
    }
    if (!mWindowTarget || mWindowTarget->getSize() != mViewportSize) {
        mWindowTarget = mRenderer->createTexture(mViewportSize, APixelFormat::R8G8B8A8_UNORM, TextureFilter::LINEAR);
        mWindowTarget->setOrigin(mFlipY ? TextureOrigin::BOTTOM_LEFT : TextureOrigin::TOP_LEFT);
    }
}

uint32_t OpenGLRenderingContext::getDefaultFb() const noexcept {
    return gl::Framebuffer::DEFAULT_FB;
}

AImage OpenGLRenderingContext::makeScreenshot() {
    bindContext();
    if (mWindowTarget) {
        auto result = mRenderer->readback(mWindowTarget);
        result.mirrorVertically();   // opengl origin is the bottom left corner
        return result;
    }
    return {};
}

void OpenGLRenderingContext::presentToBackbuffer() {
    AUI_DEFER {
        if (const auto& observer = gl::IOpenGLObserver::current()) {
            observer->onFrameEnd();
        }
    };
    if (!mWindowTarget || !mBackbufferTarget) {
        return;
    }

    mPresentDisplayList.clear();
    ADisplayListCanvas canvas(mPresentDisplayList, *mRenderer);
    canvas.clear(AColor::TRANSPARENT_BLACK);
    canvas.rectangle(
        APaint {
            .brush = ATexturedBrush {
                .texture = mWindowTarget,
                .imageRendering = ImageRendering::SMOOTH,
                .premultiplied = true,
            },
            //.blending = Blending::CLEAR,
        },
        {0.f, 0.f},
        glm::vec2(mViewportSize));
    mPresentDisplayList.optimize();
    mPresentDisplayList.draw(*mRenderer, mBackbufferTarget);
    mPresentDisplayList.clear();
}
