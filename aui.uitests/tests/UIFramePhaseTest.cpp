/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <AUI/UITest.h>
#include <AUI/Platform/IRenderingContext.h>
#include <AUI/Util/AAssertionFailedException.h>
#include <AUI/Util/UIBuildingHelpers.h>

namespace {
class UIFramePhaseTest : public testing::UITest {};

TEST_F(UIFramePhaseTest, BeforeFrameQueueReceivesWindowRendererOnFirstFrame) {
    bool called = false;
    const auto window = _new<AWindow>();
    window->beforeFrameQueue().enqueue([&](IRenderer& renderer) {
        EXPECT_EQ(renderer.getWindow(), window.get());
        called = true;
    });
    window->show();
    window->redraw();
    EXPECT_TRUE(called);
}

#if AUI_DEBUG
TEST_F(UIFramePhaseTest, RejectsRenderingDuringLayout) {
    auto window = _new<AWindow>();
    class RenderDuringLayout : public AView {
    public:
        explicit RenderDuringLayout(AWindow& window) : mWindow(window) {}
        void onLayout(glm::ivec2 size) override {
            AView::onLayout(size);
            mWindow.render({ .render = mWindow.getRenderingContext()->renderer() });
        }

    private:
        AWindow& mWindow;
    };
    window->setContents(declarative::Vertical {
        _new<RenderDuringLayout>(*window),
    });
    window->show();
    EXPECT_THROW(window->redraw(), AAssertionFailedException);
}

TEST_F(UIFramePhaseTest, RejectsLayoutDuringRendering) {
    auto window = _new<AWindow>();
    bool attempted = false;
    class LayoutDuringRender : public AView {
    public:
        explicit LayoutDuringRender(bool& attempted) : mAttempted(attempted) {}
        void render(ARenderContext context) override {
            mAttempted = true;
            EXPECT_THROW(layout(getPosition(), getSize() + glm::ivec2(1, 0)), AAssertionFailedException);
            AView::render(context);
        }

    private:
        bool& mAttempted;
    };
    window->setContents(declarative::Vertical {
        _new<LayoutDuringRender>(attempted),
    });
    window->show();
    window->redraw();
    EXPECT_TRUE(attempted);
}
#endif
}   // namespace
