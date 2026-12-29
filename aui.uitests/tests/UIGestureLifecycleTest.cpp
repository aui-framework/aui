// SPDX-License-Identifier: MPL-2.0
#include <gmock/gmock.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Ripple.h>
#include <AUI/UITest.h>
#include <AUI/Util/Declarative/Containers.h>

namespace {
class UIGestureLifecycleTest : public testing::UITest {
protected:
    _<AWindow> window;
    _<AViewContainer> panel;
    _<AView> child;
    _<AInteractionSource> source;
    _<aui::RippleState> ripple;
    _<int> clicks = _new<int>(0);
    _<AVector<aui::Interaction::Type>> gestures = _new<AVector<aui::Interaction::Type>>();
    glm::vec2 point {};

    void SetUp() override {
        UITest::SetUp();
        window = _new<AWindow>("Gestures", 160_px, 100_px);
        source = _new<AInteractionSource>();
        ripple = _new<aui::RippleState>();
        auto clickable = ass::Clickable {
            .interactionSource = source,
            .onClick = [clicks = clicks] { ++*clicks; },
        };
        child = aui::makeView(aui::View {
            .modifier = aui::Modifier {} | ass::FixedSize { 64_px } | clickable | ass::Ripple { .state = ripple },
        });
        AObject::connect(source->interaction, child, [gestures = gestures](const aui::Interaction& event) {
            using enum aui::Interaction::Type;
            if (event.type == PRESS || event.type == RELEASE || event.type == CANCEL) {
                *gestures << event.type;
            }
        });
        panel = aui::Stacked {} += {
            child,
        };
        aui::setContent(*window, panel);
        window->show();
        uitest::frame();
        point = child->getCenterPointInWindow();
    }

    void TearDown() override {
        window = nullptr;
        panel = nullptr;
        child = nullptr;
        source = nullptr;
        ripple = nullptr;
        UITest::TearDown();
    }
};
}   // namespace

TEST_F(UIGestureLifecycleTest, DisableDuringPressAllowsNextGesture) {
    window->onPointerPressed({ point });
    ASSERT_TRUE(source->pressed());
    ASSERT_TRUE(ripple->isRunning());
    child->setDisabled();
    EXPECT_FALSE(ripple->isRunning());
    EXPECT_FALSE(child->isPressed());
    EXPECT_FALSE(source->pressed());
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 0);

    child->setEnabled();
    window->onPointerPressed({ point });
    EXPECT_TRUE(source->pressed());
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 1);
    using enum aui::Interaction::Type;
    EXPECT_THAT(*gestures, testing::ElementsAre(PRESS, CANCEL, PRESS, RELEASE));
}

TEST_F(UIGestureLifecycleTest, HoverLeavesOnDisableAndReturnsOnNextMove) {
    window->onPointerMove(point, {});
    ASSERT_TRUE(source->hovered());
    child->setDisabled();
    EXPECT_FALSE(source->hovered());
    EXPECT_FALSE(child->isMouseEntered());
    window->onPointerMove(point, {});
    EXPECT_FALSE(child->isMouseHover());
    child->setEnabled();
    window->onPointerMove(point, {});
    EXPECT_TRUE(source->hovered());
}

TEST_F(UIGestureLifecycleTest, DetachingRetainedChildCancelsInputBeforeReattachment) {
    window->onPointerMove(point, {});
    window->onPointerPressed({ point });
    ASSERT_TRUE(source->hovered());
    ASSERT_TRUE(source->pressed());
    panel->removeView(child);
    EXPECT_FALSE(source->hovered());
    EXPECT_FALSE(source->pressed());
    EXPECT_FALSE(child->isMouseEntered());
    EXPECT_FALSE(child->isPressed());
    EXPECT_TRUE(panel->pointerEventsMapping().empty());

    panel->addView(child);
    uitest::frame();
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 0);
    window->onPointerMove(point, {});
    EXPECT_TRUE(source->hovered());
    window->onPointerPressed({ point });
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 1);
    using enum aui::Interaction::Type;
    EXPECT_THAT(*gestures, testing::ElementsAre(PRESS, CANCEL, PRESS, RELEASE));
}

TEST_F(UIGestureLifecycleTest, PressHandlerCanDetachItsOwnView) {
    AObject::connect(source->interaction, child, [this](const aui::Interaction& event) {
        if (event.type == aui::Interaction::PRESS) {
            panel->removeView(child);
        }
    });
    window->onPointerPressed({ point });
    EXPECT_FALSE(child->isPressed());
    EXPECT_FALSE(source->pressed());
    EXPECT_FALSE(ripple->isRunning());
    EXPECT_TRUE(panel->pointerEventsMapping().empty());
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 0);
    using enum aui::Interaction::Type;
    EXPECT_THAT(*gestures, testing::ElementsAre(PRESS, CANCEL));
}

TEST_F(UIGestureLifecycleTest, CanceledFingerCannotClickWhileAnotherFingerIsDown) {
    const auto first = APointerIndex::finger(1);
    const auto second = APointerIndex::finger(2);
    const auto position = point - glm::vec2(panel->getPositionInWindow());
    panel->onPointerPressed({ position, first });
    ASSERT_TRUE(source->pressed());
    child->setDisabled();
    child->setEnabled();
    panel->onPointerPressed({ position, second });
    ASSERT_TRUE(source->pressed());
    panel->onPointerReleased({ position, first });
    EXPECT_EQ(*clicks, 0);
    EXPECT_TRUE(source->pressed());
    panel->onPointerReleased({ position, second });
    EXPECT_EQ(*clicks, 1);
    EXPECT_FALSE(source->pressed());
}

TEST_F(UIGestureLifecycleTest, RemovingAllFromContainerWithoutLayoutCancelsGesture) {
    panel->setLayout(nullptr);
    panel->addView(child);
    child->onMouseEnter();
    child->onPointerPressed({ point });
    ASSERT_TRUE(source->hovered());
    ASSERT_TRUE(source->pressed());
    panel->removeAllViews();
    EXPECT_EQ(child->getParent(), nullptr);
    EXPECT_FALSE(source->hovered());
    EXPECT_FALSE(source->pressed());
}

TEST_F(UIGestureLifecycleTest, ParentAndChildEnabledFlagsAreIndependent) {
    window->setDisabled();
    panel->setDisabled();
    window->setEnabled();
    EXPECT_FALSE(panel->enabled());
    EXPECT_FALSE(child->enabled());

    window->setDisabled();
    panel->setEnabled();
    EXPECT_FALSE(panel->enabled());
    EXPECT_FALSE(child->enabled());
    window->setEnabled();
    EXPECT_TRUE(panel->enabled());
    EXPECT_TRUE(child->enabled());
}

TEST_F(UIGestureLifecycleTest, ChildAdoptsEnabledStateOfNewParent) {
    panel->setDisabled();
    auto added = _new<AView>();
    panel->addView(added);
    EXPECT_FALSE(added->enabled());
    panel->removeView(added);
    EXPECT_TRUE(added->enabled());
}
