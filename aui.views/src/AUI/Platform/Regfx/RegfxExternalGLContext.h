// AUI Framework - Declarative UI toolkit for modern C++20
// Copyright (C) 2020-2025 Alex2772 and Contributors
//
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <AUI/GL/Loader.h>
#include <AUI/Platform/IRenderingContext.h>
#include <AUI/Common/SharedPtr.h>

class RegfxFrameRenderer;
class RegfxGLPresenter;

/**
 * @brief regfx drawing with a GL context somebody else creates, makes current and presents: Android, iOS and
 * Emscripten windows, and [AGLEmbedContext].
 * @details
 * A frame goes to the framebuffer bound when it begins.
 */
class RegfxExternalGLContext : public IRenderingContext {
public:
    /**
     * @param loader resolves GL functions of the current context
     * @param overContent blend frames over what the framebuffer holds instead of replacing it
     */
    RegfxExternalGLContext(gl::LoadProc loader, bool overContent);
    ~RegfxExternalGLContext() override;

    void destroyNativeWindow(ASurface& window) override {}
    void beginPaint(ASurface& window) override;
    void endPaint(ASurface& window) override;
    void beginResize(ASurface& window) override {}
    void endResize(ASurface& window) override {}
    AImage makeScreenshot() override;
    [[nodiscard]] AString rendererName() const override;

    IRenderer& renderer() override;
    IRendererBackend& backend() override;
    ACanvas& canvas() override;

private:
    bool mOverContent;
    int mFramebuffer = 0;
    _unique<RegfxGLPresenter> mPresenter;
    _unique<RegfxFrameRenderer> mFrame;
};

#if AUI_PLATFORM_ANDROID || AUI_PLATFORM_IOS || AUI_PLATFORM_EMSCRIPTEN
/**
 * @brief The context of a window of a mobile platform or a web page.
 * @throws AException if OpenGL ES 3 (WebGL 2) is not available.
 */
_unique<IRenderingContext> makeRegfxPlatformContext(const IRenderingContext::Init& init);
#endif
