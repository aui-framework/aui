// SPDX-License-Identifier: MPL-2.0
#include "../Button.h"
#include "../ScrollArea.h"
#include <AUI/UITest.h>
#include <AUI/ASS/Property/MinSize.h>

namespace {
using DesignSystemTest = testing::UITest;
using aui::operator+=;

TEST_F(DesignSystemTest, IndependentButtons) {
    auto window = _new<AWindow>("Buttons", 240_dp, 120_dp);
    window->show();
    int standardClicks = 0;
    int projectClicks = 0;
    auto face = aui::makeView(aui::Label { .text = "Project" });
    aui::setContent(*window, my_org::Vertical {} += {
        aui::Button { .onClick = [&] { ++standardClicks; } } += {
            aui::Label { .text = "Standard" },
        },
        my_org::Button { .accent = 0x86cfb7_rgb, .onClick = [&] { ++projectClicks; } } += {
            face,
        },
    });
    By::text("Standard").perform(click());
    EXPECT_EQ(standardClicks, 1);
    EXPECT_EQ(projectClicks, 0);
    EXPECT_FALSE(face->getAnimator());
    By::text("Project").perform(click());
    EXPECT_EQ(standardClicks, 1);
    EXPECT_EQ(projectClicks, 1);
    EXPECT_TRUE(face->getAnimator());
}

TEST_F(DesignSystemTest, WheelAndThumbShareState) {
    auto window = _new<AWindow>("Scrolling", 200_dp, 120_dp);
    window->show();
    auto state = _new<aui::AScrollAreaState>();
    auto content = _new<AView>();
    content->setFixedSize({ 600, 600 });
    auto area = my_org::ScrollArea { .modifier = ass::MinSize { 200_dp, 120_dp }, .state = state } += {
        content,
    };
    aui::setContent(*window, area);
    uitest::frame();
    ASSERT_GT(state->horizontal.metrics()->viewportSize, 0);
    ASSERT_GT(state->vertical.metrics()->viewportSize, 0);
    ASSERT_GT(state->horizontal.metrics()->maximum(), 0);
    ASSERT_GT(state->vertical.metrics()->maximum(), 0);
    const auto origin = content->getPositionInWindow();
    area->onScroll(AScrollEvent { .origin = { 25, 25 }, .delta = { 20, 40 } });
    EXPECT_EQ(content->getPositionInWindow(), origin - glm::ivec2(20, 40));

    const auto frame = _cast<AViewContainer>(area->getViews().front());
    ASSERT_EQ(frame->getViews().size(), 3);
    for (auto index : { 1, 2 }) {
        const auto bar = frame->getViews()[index];
        const auto start = bar->getPositionInWindow() + glm::ivec2(1);
        const auto end = start + bar->getSize();
        const auto pointer = APointerIndex::button(AInput::LBUTTON);
        window->onPointerPressed({ .position = start, .pointerIndex = pointer });
        window->onPointerMove(end, { .pointerIndex = pointer });
        window->onPointerReleased({ .position = end, .pointerIndex = pointer });
    }
    const auto maximum = glm::ivec2(state->horizontal.metrics()->maximum(), state->vertical.metrics()->maximum());
    EXPECT_EQ(content->getPositionInWindow(), origin - maximum);
}
}   // namespace
