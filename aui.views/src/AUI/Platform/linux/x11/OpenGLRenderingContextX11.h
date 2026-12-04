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

#include <AUI/Platform/OpenGLRenderingContext.h>
#include <AUI/Platform/linux/x11/RenderingContextX11.h>
#include <GL/glx.h>

#include <vector>

class OpenGLRenderingContextX11: public OpenGLRenderingContext, public RenderingContextX11 {
public:
    using OpenGLRenderingContext::OpenGLRenderingContext;

    ~OpenGLRenderingContextX11() override = default;
    void init(const Init& init);
    void destroyNativeWindow(ASurface& window) override;
    void beginPaint(ASurface& window) override;
    void endPaint(ASurface& window) override;
    void beginResize(ASurface& window) override;
    bool isVsyncSupported() const noexcept override;
    int swapInterval() const override;
    void setSwapInterval(int interval) override;

protected:
    inline static std::vector<AWindow*> sVsyncTargets;
    inline static bool sVsyncSupported = false;
    inline static int sRequestedSwapInterval = 1;
    static void updateVsyncTargets();

private:
    static GLXContext ourContext;
    GLXWindow mGlxWindow = None;

    bool mUpdateVsync = false;
    int mSwapInterval = 0;
    void applyVsyncState();
};
