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
// Created by alex2772 on 9/4/23.
//

#include <AUI/Platform/SoftwareRenderingContext.h>
#include <AUI/Render/ARender/Software/SoftwareRenderer.h>
#include <AUI/Font/ITextEngine.h>
#include "AStubWindowManager.h"

static aui::lazy<AStubWindowManager::Config> gStubWindowManagerConfig = [] {
    return AStubWindowManager::Config{
        .renderer = std::make_unique<SoftwareRenderer>()
    };
};

class StubRenderingContext: public SoftwareRenderingContext {
public:
    StubRenderingContext(AStubWindowManager& parent): mParent(parent) {}

    void init(const Init& init)
#if !AUI_PLATFORM_LINUX
      override
#endif
    {
        init.window.updateDpi();
        reallocate(init.window);
        mRenderer = std::static_pointer_cast<SoftwareRenderer>(gStubWindowManagerConfig->renderer);
        mCanvas = std::make_unique<ADisplayListCanvas>(mDrawList, *gStubWindowManagerConfig->renderer);
        mRendererWrapper = std::make_unique<AUIRenderer>(*mCanvas, *gStubWindowManagerConfig->renderer);
        // the renderer is shared by every stub window and made once: a regfx window opened since then has installed
        // its text engine, and text drawn by the software renderer is measured by FreeType
        aui::ITextEngine::setCurrent(nullptr);
    }

    ~StubRenderingContext() override = default;

    void destroyNativeWindow(ASurface& window) override {

    }

    void beginPaint(ASurface& window) override {
        SoftwareRenderingContext::beginPaint(window);
    }

    void endPaint(ASurface& window) override {
        mDrawList.optimize();
        mDrawList.draw(backend(), mWindowTarget);
        mDrawList.clear();
    }

    IRendererBackend& backend() override {
        return *gStubWindowManagerConfig->renderer;
    }

    ACanvas& canvas() override {
        return *mCanvas;
    }

private:
    AStubWindowManager& mParent;
};

void AStubWindowManager::initNativeWindow(const IRenderingContext::Init& init) {
    auto context = std::make_unique<StubRenderingContext>(*this);
    context->init(init);
    init.setRenderingContext(std::move(context));
}

void AStubWindowManager::drawFrame(AWindow& window) {
    for (auto& w : AWindow::getWindowManager().getWindows()) {
        w->getRenderingContext()->beginResize(*w);
        w->pack();
        w->getRenderingContext()->endResize(*w);
        w->getRenderingContext()->beginPaint(window);
        w->redraw();
        w->getRenderingContext()->endPaint(window);
        // the frame is drawn; see AWindow::isFrameScheduled
#if AUI_PLATFORM_WIN
        w->mRedrawFlag = true;
#else
        w->mRedrawFlag = false;
#endif
    }
}

void AStubWindowManager::setConfig(Config config) {
    gStubWindowManagerConfig = std::move(config);
}

AImage AStubWindowManager::makeScreenshot(AWindow& window) {
    drawFrame(window);
    return window.getRenderingContext()->makeScreenshot();
}
