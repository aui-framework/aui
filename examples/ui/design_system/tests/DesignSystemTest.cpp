// SPDX-License-Identifier: MPL-2.0
#include "../Button.h"
#include "../TextField.h"
#include "../ScrollArea.h"
#include <AUI/UITest.h>
#include <array>
#include <AUI/ASS/Property/MinSize.h>

namespace {
using DesignSystemTest = testing::UITest;
using aui::operator+=;

TEST_F(DesignSystemTest, TypographyPreservesScaledSizes) {
    using namespace my_org::typography;
    for (const auto& [font, size] : std::array {
             std::pair { CAPTION, 12_dp },
             std::pair { SMALL, 14_dp },
             std::pair { DETAIL, 15_dp },
             std::pair { BODY, 16_dp },
             std::pair { EMPHASIS, 17_dp },
             std::pair { TITLE, 24_dp },
             std::pair { DISPLAY, 34_dp },
         }) {
        EXPECT_EQ(font.getUnit(), AMetric::T_PT);
        EXPECT_FLOAT_EQ(font.getValuePx(), size.getValuePx());
    }
}

TEST_F(DesignSystemTest, PrefixIsOutsideEditor) {
    auto window = _new<AWindow>("Text field", 240_dp, 120_dp);
    auto value = _new<AProperty<AString>>();
    auto field = aui::makeView(my_org::TextField {
        .prefix = "@",
        .text = AUI_REACT(**value),
        .onTextChanged = [value](AString text) { *value = std::move(text); },
    });
    aui::setContent(*window, field);
    window->show();
    By::text("@").perform(click());
    auto editor = _cast<AAbstractTextField>(By::type<AAbstractTextField>().one());
    ASSERT_TRUE(editor);
    EXPECT_TRUE(editor->hasFocus());
    EXPECT_FALSE(editor->getAssNames().contains(".input-field"));
    editor->onCharEntered('x');
    EXPECT_EQ(**value, "x");
    *value = "test";
    EXPECT_EQ(editor->getText(), "test");
}

TEST_F(DesignSystemTest, DefaultButtonFollowsWindowAndVisibility) {
    auto window = _new<AWindow>("Default", 240_dp, 120_dp);
    int clicks = 0;
    auto button = aui::Button { .onClick = [&] { ++clicks; }, .isDefault = true } += {
        aui::Label { .text = "Apply" },
    };
    auto panel = aui::Vertical {} += {
        button,
    };
    aui::setContent(*window, panel);
    window->show();
    auto enter = [&] {
        window->onKeyDown(AInput::RETURN);
        window->onKeyUp(AInput::RETURN);
    };
    enter();
    EXPECT_EQ(clicks, 1);
    panel->setVisibility(Visibility::GONE);
    EXPECT_EQ(button->getVisibilityRecursive(), Visibility::GONE);
    enter();
    panel->setVisibility(Visibility::VISIBLE);
    button->setDisabled();
    enter();
    EXPECT_EQ(clicks, 1);
    button->setEnabled(true);
    panel->removeAllViews();
    enter();
    EXPECT_EQ(clicks, 1);
    panel->addView(button);
    enter();
    EXPECT_EQ(clicks, 2);
}

TEST_F(DesignSystemTest, TabSkipsDisabledAndHiddenEditors) {
    auto window = _new<AWindow>("Tab", 240_dp, 120_dp);
    auto first = aui::makeView(aui::TextField {});
    auto disabled = aui::makeView(aui::TextField {});
    disabled->setDisabled();
    auto hidden = aui::Vertical { .modifier = Visibility::GONE } += {
        aui::TextField {},
    };
    auto last = aui::makeView(aui::BasicTextField {});
    aui::setContent(*window, aui::Vertical {} += {
                                 first,
                                 disabled,
                                 hidden,
                                 last,
                             });
    window->show();
    first->focus();
    uitest::frame();
    window->focusNextView();
    uitest::frame();
    EXPECT_TRUE(last->hasFocus());
    window->focusNextView();
    uitest::frame();
    EXPECT_TRUE(first->hasFocus());
    first->setDisabled();
    last->setDisabled();
    window->focusNextView();
    uitest::frame();
    EXPECT_FALSE(disabled->hasFocus());
    EXPECT_FALSE(last->hasFocus());
}

TEST_F(DesignSystemTest, IndependentButtons) {
    auto window = _new<AWindow>("Buttons", 240_dp, 120_dp);
    window->show();
    int standardClicks = 0;
    int projectClicks = 0;
    auto height = _new<AProperty<AMetric>>(my_org::layout::BUTTON_HEIGHT);
    auto face = aui::makeView(aui::Label { .text = "Project" });
    aui::setContent(*window, my_org::Vertical {} += {
                                 aui::Button { .onClick = [&] { ++standardClicks; } } += {
                                     aui::Label { .text = "Standard" },
                                 },
                                 my_org::Button {
                                     .modifier = AUI_REACT(aui::Modifier {} | ass::MinSize { {}, **height }),
                                     .accent = 0x86cfb7_rgb,
                                     .onClick = [&] { ++projectClicks; },
                                 } += {
                                     face,
                                 },
                             });
    By::text("Standard").perform(click());
    EXPECT_EQ(standardClicks, 1);
    EXPECT_EQ(projectClicks, 0);
    By::text("Project").perform(click());
    EXPECT_EQ(standardClicks, 1);
    EXPECT_EQ(projectClicks, 1);
    *height = my_org::layout::COMPACT_HEIGHT;
    uitest::frame();
    By::text("Project").perform(click());
    EXPECT_EQ(projectClicks, 2);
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
