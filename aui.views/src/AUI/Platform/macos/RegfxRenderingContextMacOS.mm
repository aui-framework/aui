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

// metal-cpp's implementation: must be defined in exactly one translation unit
#define NS_PRIVATE_IMPLEMENTATION
#define CA_PRIVATE_IMPLEMENTATION
#define MTL_PRIVATE_IMPLEMENTATION
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <QuartzCore/QuartzCore.hpp>

#include <AUI/Render/Regfx/RegfxFrameRenderer.h>
#include <AUI/Platform/Regfx/RegfxGL.h>
#include <regfx/backend_metal.hpp>
#include "RegfxRenderingContextMacOS.h"

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Common/AException.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <OpenGL/OpenGL.h>
#include <dlfcn.h>

namespace {

constexpr auto LOG_TAG = "RegfxMacOS";

/// The Metal device and queue are shared by windows.
struct MetalHolder {
    MTL::Device* device = nullptr;
    MTL::CommandQueue* queue = nullptr;
    ~MetalHolder() {
        if (queue) queue->release();
        if (device) device->release();
    }
};
_weak<MetalHolder> gMetalHolderWeak;
_weak<RegfxRuntime> gMetalRuntimeWeak;

NSOpenGLContext* gGlContext = nil;

void* glLoader(const char* name) {
    static void* handle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
    return dlsym(handle, name);
}

class RegfxRenderingContextMacOS final : public CommonRenderingContext {
public:
    explicit RegfxRenderingContextMacOS(ARenderingContextOptions::Regfx::Api api) : mApi(api) {}

    ~RegfxRenderingContextMacOS() override {
        mFrame.reset();
    }

    void init(const Init& init) override {
        CommonRenderingContext::init(init);
        NSWindow* window = static_cast<NSWindow*>(init.window.mHandle);
        NSView* view = [window contentView];
        using Api = ARenderingContextOptions::Regfx::Api;
        switch (mApi) {
            case Api::METAL: {
                mHolder = gMetalHolderWeak.lock();
                if (!mHolder) {
                    mHolder = std::make_shared<MetalHolder>();
                    mHolder->device = MTL::CreateSystemDefaultDevice();
                    if (!mHolder->device) {
                        throw AException("regfx: no Metal device");
                    }
                    mHolder->queue = mHolder->device->newCommandQueue();
                    gMetalHolderWeak = mHolder;
                }
                _<RegfxRuntime> runtime = gMetalRuntimeWeak.lock();
                if (!runtime) {
                    std::unique_ptr<regfx::MetalDevice> device(regfx::MetalDevice::Create());
                    if (!device) {
                        throw AException("regfx: unable to create a Metal device");
                    }
                    device->init(mHolder->device, mHolder->queue);
                    runtime = RegfxRuntime::make(std::move(device), mHolder);
                    gMetalRuntimeWeak = runtime;
                }
                mMetalDevice = static_cast<regfx::MetalDevice*>(&runtime->device());

                CAMetalLayer* layer = [CAMetalLayer layer];
                layer.device = (id<MTLDevice>)mHolder->device;
                // regfx writes sRGB-encoded values itself: an _sRGB target would encode them twice
                layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
                layer.framebufferOnly = YES;
                [view setWantsLayer:YES];
                [view setLayer:layer];
                mLayer = layer;
                mFrame = std::make_unique<RegfxFrameRenderer>(std::move(runtime));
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
                mGL = RegfxGLPresenter::make(glLoader);
                mFrame = std::make_unique<RegfxFrameRenderer>(mGL->runtime());
                break;
            }
            default:
                throw AException("regfx: this graphics API is not supported on macOS");
        }
        ALogger::info(LOG_TAG) << "regfx is ready";
    }

    void destroyNativeWindow(ASurface& window) override {
        mFrame.reset();
        mGL.reset();
        CommonRenderingContext::destroyNativeWindow(window);
    }

    void beginPaint(ASurface& window) override {
        CommonRenderingContext::beginPaint(window);
        if (mGL) {
            [gGlContext setView:[static_cast<NSWindow*>(static_cast<AWindow&>(window).mHandle) contentView]];
            [gGlContext makeCurrentContext];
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
                    auto target = mMetalDevice->wrapSurface(
                        (__bridge MTL::Texture*)texture, { uint32_t(texture.width), uint32_t(texture.height) });
                    mFrame->end(target);
                    if (layer.displaySyncEnabled != (mSwapInterval > 0)) {
                        layer.displaySyncEnabled = mSwapInterval > 0;
                    }
                    id<MTLCommandBuffer> buffer = [(id<MTLCommandQueue>)mHolder->queue commandBuffer];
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

    bool isVsyncSupported() const noexcept override { return mLayer != nullptr; }
    int swapInterval() const override { return mSwapInterval; }
    void setSwapInterval(int interval) override {
        if (!isVsyncSupported()) {
            throw AException("VSync is unsupported");
        }
        mSwapInterval = interval;
    }

private:
    ARenderingContextOptions::Regfx::Api mApi;
    int mSwapInterval = 1;
    _<MetalHolder> mHolder;
    regfx::MetalDevice* mMetalDevice = nullptr;
    void* mLayer = nullptr;
    _unique<RegfxGLPresenter> mGL;
    _unique<RegfxFrameRenderer> mFrame;
};

}   // namespace

std::unique_ptr<CommonRenderingContext> makeRegfxRenderingContextMacOS(ARenderingContextOptions::Regfx::Api api) {
    return std::make_unique<RegfxRenderingContextMacOS>(api);
}
