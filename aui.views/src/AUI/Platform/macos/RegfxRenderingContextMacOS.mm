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

// C++ goes before Cocoa: Objective-C's Nil macro breaks range-v3. No metal-cpp here, see RegfxMetalMacOS.
#include <AUI/Render/Regfx/RegfxFrameRenderer.h>
#include <AUI/Platform/Regfx/RegfxGL.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Common/AException.h>
#include <AUI/Common/AOptional.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include "RegfxMetalMacOS.h"
#include "RegfxRenderingContextMacOS.h"
#include <dlfcn.h>

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <OpenGL/OpenGL.h>

namespace {

static const ALogCategory LOG_TAG { "RegfxMacOS" };

NSOpenGLContext* gGlContext = nil;

void* glLoader(const char* name) {
    static void* handle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
    return dlsym(handle, name);
}

class RegfxRenderingContextMacOS final : public CommonRenderingContext {
public:
    explicit RegfxRenderingContextMacOS(ARenderingContextOptions::Regfx::Api api)
      : mApi(api)
      , mSwapInterval(
            (ARenderingContextOptions::get().flags & ARenderContextFlags::NO_VSYNC) == ARenderContextFlags::DEFAULT ? 1
                                                                                                                 : 0) {}

    ~RegfxRenderingContextMacOS() override {
        mFrame.reset();
    }

    void init(const Init& init) override {
        CommonRenderingContext::init(init);
        NSWindow* window = static_cast<NSWindow*>(init.window.nativeHandle());
        NSView* view = [window contentView];
        using Api = ARenderingContextOptions::Regfx::Api;
        switch (mApi) {
            case Api::METAL: {
                mMetal = std::make_unique<RegfxMetalMacOS>();

                CAMetalLayer* layer = [CAMetalLayer layer];
                layer.device = (__bridge id<MTLDevice>)mMetal->device();
                // regfx writes sRGB-encoded values itself: an _sRGB target would encode them twice
                layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
                layer.framebufferOnly = YES;
                [view setWantsLayer:YES];
                [view setLayer:layer];
                mLayer = layer;
                mFrame = std::make_unique<RegfxFrameRenderer>(mMetal->runtime());
                break;
            }
            case Api::OPENGL: {
                if (!gGlContext) {
                    const NSOpenGLPixelFormatAttribute attributes[] = {
                        NSOpenGLPFAAccelerated, NSOpenGLPFADoubleBuffer, NSOpenGLPFAOpenGLProfile,
                        NSOpenGLProfileVersion4_1Core, NSOpenGLPFAColorSize, 24, NSOpenGLPFAAlphaSize, 8,
                        NSOpenGLPFAStencilSize, 8, 0,
                    };
                    NSOpenGLPixelFormat* format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attributes];
                    if (!format) {
                        throw AException("regfx: failed to initialize NSOpenGLPixelFormat");
                    }
                    gGlContext = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
                    [format release];
                    if (!gGlContext) {
                        throw AException("regfx: failed to initialize NSOpenGLContext");
                    }
                }
                [view setWantsBestResolutionOpenGLSurface:YES];
                [gGlContext setView:view];
                [gGlContext makeCurrentContext];
                applyGlSwapInterval();
                mGL = RegfxGLPresenter::make(glLoader);
                mFrame = std::make_unique<RegfxFrameRenderer>(mGL->runtime());
                break;
            }
            default:
                throw AException("regfx: this graphics API is not supported on macOS");
        }
        aui::logger().info(LOG_TAG) << "regfx is ready";
    }

    void destroyNativeWindow(ASurface& window) override {
        mFrame.reset();
        mGL.reset();
        CommonRenderingContext::destroyNativeWindow(window);
    }

    void beginPaint(ASurface& window) override {
        CommonRenderingContext::beginPaint(window);
        if (mGL) {
            [gGlContext setView:[static_cast<NSWindow*>(static_cast<AWindow&>(window).nativeHandle()) contentView]];
            [gGlContext makeCurrentContext];
        }
        // the requested swap interval is applied at the start of the frame (see setSwapInterval): the GL context is
        // current here, so the driver picks the change up for sure
        if (mPendingSwapInterval) {
            mSwapInterval = *mPendingSwapInterval;
            mPendingSwapInterval = std::nullopt;
            if (mGL) {
                applyGlSwapInterval();
            }
        }
        mFrame->begin(window.getSize());
    }

    void endPaint(ASurface& window) override {
        if (mLayer) {
            CAMetalLayer* layer = (CAMetalLayer*)mLayer;
            const auto size = window.getSize();
            if (size.x > 0 && size.y > 0) {
                const CGSize wanted = CGSizeMake(size.x, size.y);
                if (!CGSizeEqualToSize(layer.drawableSize, wanted)) {
                    layer.drawableSize = wanted;
                }
                id<CAMetalDrawable> drawable = [layer nextDrawable];
                if (drawable) {
                    id<MTLTexture> texture = drawable.texture;
                    auto target = mMetal->wrapSurface(
                        (__bridge void*)texture, { uint32_t(texture.width), uint32_t(texture.height) });
                    mFrame->end(target);
                    if (layer.displaySyncEnabled != (mSwapInterval > 0)) {
                        layer.displaySyncEnabled = mSwapInterval > 0;
                    }
                    id<MTLCommandBuffer> buffer = [(__bridge id<MTLCommandQueue>)mMetal->queue() commandBuffer];
                    [buffer presentDrawable:drawable];
                    [buffer commit];
                } else {
                    mFrame->end(nullptr);
                }
            } else {
                mFrame->end(nullptr);
            }
        } else if (mGL) {
            mFrame->end(mGL->acquire(window.getSize()), true);
            [gGlContext flushBuffer];
        }
        CommonRenderingContext::endPaint(window);
    }

    void beginResize(ASurface& window) override {
        if (mGL) {
            [gGlContext update];
            [gGlContext makeCurrentContext];
        }
    }
    void endResize(ASurface& window) override {
        if (mGL) {
            [gGlContext update];
            [gGlContext makeCurrentContext];
        }
    }

    AImage makeScreenshot() override {
        if (mGL) {
            [gGlContext makeCurrentContext];
        }
        return mFrame->screenshot();
    }

    AString rendererName() const override {
        return mApi == ARenderingContextOptions::Regfx::Api::METAL ? "regfx / Metal" : "regfx / OpenGL";
    }

    IRenderer& renderer() override { return mFrame->renderer(); }
    IRendererBackend& backend() override { return mFrame->backend(); }
    ACanvas& canvas() override { return mFrame->canvas(); }

    bool isVsyncSupported() const noexcept override { return mLayer != nullptr || mGL != nullptr; }
    int swapInterval() const override { return mSwapInterval; }
    void setSwapInterval(int interval) override {
        if (!isVsyncSupported()) {
            throw AException("VSync is unsupported");
        }
        // only record the request: it's applied at the start of the next frame (see beginPaint), as documented in
        // IRenderingContext::setSwapInterval. Applying it right here would mutate the shared GL context outside the
        // frame flow: the context is not guaranteed to be current for the caller, and a window initialized later on
        // the same context (last writer wins) resets the parameter back, leaving frames unthrottled forever while
        // swapInterval() keeps reporting the requested state.
        mPendingSwapInterval = interval;
    }

private:
    ARenderingContextOptions::Regfx::Api mApi;
    /// 0 lets frames go as fast as they are rendered; applied to the layer at each frame (Metal) or at the start of
    /// the frame (OpenGL)
    int mSwapInterval;
    /// requested swap interval awaiting its frame; empty when mSwapInterval is up to date
    AOptional<int> mPendingSwapInterval;
    _unique<RegfxMetalMacOS> mMetal;
    void* mLayer = nullptr;
    _unique<RegfxGLPresenter> mGL;

    void applyGlSwapInterval() {
        // the context is shared by the windows: the last window to set it wins
        const GLint value = mSwapInterval;
        [gGlContext setValues:&value forParameter:NSOpenGLContextParameterSwapInterval];
    }
    _unique<RegfxFrameRenderer> mFrame;
};

}   // namespace

std::unique_ptr<CommonRenderingContext> makeRegfxRenderingContextMacOS(ARenderingContextOptions::Regfx::Api api) {
    return std::make_unique<RegfxRenderingContextMacOS>(api);
}
