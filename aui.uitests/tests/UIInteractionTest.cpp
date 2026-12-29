// SPDX-License-Identifier: MPL-2.0
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Ripple.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>

using namespace aui;
using namespace ass;

namespace {
class UIInteractionTest : public testing::UITest {
protected:
    _<AInteractionSource> source = _new<AInteractionSource>();
    _<AView> view = _new<AView>();

    void SetUp() override {
        UITest::SetUp();
        view->setModifier(Clickable { .interactionSource = source });
    }

    void TearDown() override {
        view = nullptr;
        source = nullptr;
        UITest::TearDown();
    }
};
}   // namespace

TEST_F(UIInteractionTest, PressPairsWithReleaseOrCancelForEachPointer) {
    auto events = _new<AVector<Interaction>>();
    AObject::connect(source->interaction, view, [events](const Interaction& event) { *events << event; });
    const auto first = APointerIndex::finger(1);
    const auto second = APointerIndex::finger(2);
    auto interactions = source;
    APropertyPrecomputed<bool> pressed = AUI_REACT(interactions->pressed());
    EXPECT_FALSE(*pressed);
    view->onPointerPressed({ { 10, 20 }, first });
    view->onPointerPressed({ { 10, 20 }, first });
    view->onPointerPressed({ { 25, 30 }, second });
    EXPECT_TRUE(*pressed);
    view->onPointerReleased({ { 12, 21 }, first });
    EXPECT_TRUE(*pressed);
    view->onClickPrevented();
    EXPECT_FALSE(*pressed);
    view->onPointerReleased({ { 26, 31 }, second, false });
    ASSERT_EQ(events->size(), 4);
    EXPECT_EQ((*events)[0].type, Interaction::PRESS);
    EXPECT_EQ((*events)[0].position, glm::vec2(10, 20));
    EXPECT_EQ((*events)[1].pointerIndex, second);
    EXPECT_EQ((*events)[2].type, Interaction::RELEASE);
    EXPECT_EQ((*events)[2].position, glm::vec2(12, 21));
    EXPECT_EQ((*events)[3].type, Interaction::CANCEL);
    EXPECT_EQ((*events)[3].pointerIndex, second);
    EXPECT_EQ((*events)[3].position, glm::vec2(25, 30));
}

TEST_F(UIInteractionTest, ClickableOnTransparentContainerReceivesOneClick) {
    auto window = _new<AWindow>("Clickable", 120_px, 80_px);
    auto clicks = _new<int>(0);
    auto panel = Stacked { .modifier = FixedSize { 80_px, 48_px } } += {};
    window->setContents(Centered {} += {
        panel,
    });
    window->show();
    uitest::frame();
    auto chain = Modifier {} | FixedSize { 80_px, 48_px } | Clickable { .onClick = [clicks] { ++*clicks; } };
    panel->setModifier(chain);
    panel->setModifier(chain);
    uitest::frame();
    EXPECT_TRUE(panel->consumesClick({ 10, 10 }));
    const auto point = glm::vec2(panel->getPositionInWindow() + glm::ivec2(10, 10));
    window->onPointerPressed({ point });
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 1);
    panel->click();
    EXPECT_EQ(*clicks, 2);
    panel->setModifier({});
    panel->click();
    EXPECT_EQ(*clicks, 2);
}

TEST_F(UIInteractionTest, SharedSourceRemembersOverlappingInputsAndFocus) {
    auto another = _new<AView>();
    another->setModifier(Clickable { .interactionSource = source });
    view->onPointerPressed({ { 1, 2 } });
    another->onPointerPressed({ { 5, 6 } });
    view->onFocusAcquired();
    EXPECT_TRUE(source->focused());
    view->setModifier({});
    EXPECT_FALSE(source->focused());
    EXPECT_TRUE(source->pressed());
    another = nullptr;
    EXPECT_FALSE(source->pressed());
}

TEST_F(UIInteractionTest, HoverAndFocusAreReleasedOnDisable) {
    auto window = _new<AWindow>("Hover", 100_px, 60_px);
    window->setContents(Centered {} += {
        view,
    });
    window->show();
    uitest::frame();
    view->onMouseEnter();
    EXPECT_TRUE(source->hovered());
    view->onMouseLeave();
    EXPECT_FALSE(source->hovered());
    view->onFocusAcquired();
    view->onPointerPressed({ { 3, 5 } });
    view->setEnabled(false);
    EXPECT_FALSE(source->pressed());
    EXPECT_FALSE(source->focused());
}

TEST_F(UIInteractionTest, RippleCanObserveADifferentSurfaceAndCancelsWithTheGesture) {
    auto effect = _new<AView>();
    auto ripple = _new<RippleState>();
    auto listener = Modifier { Ripple { .state = ripple } } | Modifier { Clickable { .interactionSource = source } };
    effect->setModifier(listener);
    effect->setModifier(listener);
    view->onPointerPressed({ { 6, 8 } });
    ASSERT_TRUE(ripple->isRunning());
    EXPECT_EQ(*ripple->origin(), glm::vec2(6, 8));
    view->onPointerReleased({ { 15, 20 }, {}, false });
    EXPECT_FALSE(ripple->isRunning());
    effect->setModifier({});
    view->onPointerPressed({ { 1, 3 } });
    EXPECT_FALSE(ripple->isRunning());
}

TEST_F(UIInteractionTest, ReplacingReactiveModifierPreservesPressAndActivatesLatestHandler) {
    auto count = _new<int>(0);
    auto interactions = source;
    auto chain = [interactions, count](int increment) {
        return Modifier {} | Clickable {
            .interactionSource = interactions,
            .onClick = [count, increment] { *count += increment; },
        };
    };
    view->setModifier(chain(1));
    view->onPointerPressed({ { 2, 4 } });
    view->setModifier(chain(2));
    EXPECT_TRUE(source->pressed());
    view->onPointerReleased({ { 2, 4 } });
    EXPECT_FALSE(source->pressed());
    EXPECT_EQ(*count, 2);
}

TEST_F(UIInteractionTest, ClickableReceivesKeyboardActivationOnDefaultButton) {
    auto window = _new<AWindow>("Default", 120_px, 80_px);
    auto clicks = _new<int>(0);
    auto button = buttonSurface(true);
    button->setModifier(Clickable { .interactionSource = source, .onClick = [clicks] { ++*clicks; } });
    window->setContents(Centered {} += {
        button,
    });
    window->show();
    uitest::frame();
    window->onKeyDown(AInput::RETURN);
    window->onKeyUp(AInput::RETURN);
    EXPECT_EQ(*clicks, 1);
    EXPECT_FALSE(source->pressed());
    button->setEnabled(false);
    window->onKeyDown(AInput::RETURN);
    window->onKeyUp(AInput::RETURN);
    EXPECT_EQ(*clicks, 1);
}

TEST_F(UIInteractionTest, RebuiltChainsKeepOneSubscriptionAndDetachFromOldSources) {
    struct Counter final : Indication {
        explicit Counter(_<int> presses) : presses(std::move(presses)) {}
        void onInteraction(const Interaction& event) override {
            if (event.type == Interaction::PRESS) {
                ++*presses;
            }
        }
        void draw(IRenderer&, glm::vec2) const override {}
        _<int> presses;
    };

    auto presses = _new<int>(0);
    auto effect = _new<AView>();
    auto observe = [&](const _<AInteractionSource>& interactions) {
        Modifier chain = Clickable { .interactionSource = interactions };
        chain.indication([presses](AView&, std::unique_ptr<Indication>) {
            return std::make_unique<Counter>(presses);
        });
        effect->setModifier(std::move(chain));
    };
    effect->setModifier(Clickable {});
    observe(source);
    observe(source);
    view->onPointerPressed({ { 1, 2 } });
    view->onPointerReleased({ { 1, 2 } });
    EXPECT_EQ(*presses, 1);
    observe(_new<AInteractionSource>());
    view->onPointerPressed({ { 1, 2 } });
    EXPECT_EQ(*presses, 1);
    effect->onPointerPressed({ { 3, 4 } });
    EXPECT_EQ(*presses, 2);
}
