// SPDX-License-Identifier: MPL-2.0
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Util/Declarative/AInteractionSource.h>
#include <AUI/UITest.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ATextField.h>
#include <AUI/Util/Declarative/Modifiers.h>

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

TEST_F(UIInteractionTest, InsetBorderDrawsOverContentAtFractionalDensity) {
    auto window = _new<AWindow>("Border", 120_px, 90_px);
    auto panel = Stacked {
        .modifier = Modifier {} | aui::Size { 52_px } | aui::Background { AColor::WHITE } | aui::Padding { 6_px }
                    | aui::Stroke { 1_dp, AColor::RED },
    } += {
        View { .modifier = Modifier {} | aui::FillMaxSize {} | aui::Background { AColor::BLUE } },
    };
    window->setContents(Centered {} += { panel, });
    window->show();
    window->setScalingParams({ .scalingFactor = 1.25f });
    uitest::frame();
    const auto shot = ScreenshotAnalyzer::makeScreenshot().clip(panel);
    ASSERT_EQ(shot.image().size(), glm::uvec2(52));
    EXPECT_EQ(shot.image().get({ 5, 26 }), AColor::WHITE);
    EXPECT_EQ(shot.image().get({ 6, 26 }), AColor::RED);
    EXPECT_EQ(shot.image().get({ 7, 26 }), AColor::RED);
    EXPECT_EQ(shot.image().get({ 8, 26 }), AColor::BLUE);
}

TEST_F(UIInteractionTest, ReactiveOutlineAndBackgroundTrackIndependentReads) {
    auto fill = _new<AProperty<AColor>>(AColor::WHITE);
    auto outline = _new<AProperty<AColor>>(AColor::RED);
    auto frame = Modifier {} | aui::Padding { 4_px } | AUI_REACT(aui::Stroke { 2_px, **outline });
    auto panel = makeView(View {
        .modifier = Modifier {} | aui::Size { 52_px } | AUI_REACT(aui::Background { **fill }) | frame,
    });
    auto window = _new<AWindow>("Outline", 120_px, 90_px);
    window->setContents(Centered {} += { panel, });
    window->show();
    auto check = [&](AColor inside, AColor edge) {
        uitest::frame();
        const auto shot = ScreenshotAnalyzer::makeScreenshot().clip(panel);
        EXPECT_EQ(shot.image().get({ 4, 26 }), edge);
        EXPECT_EQ(shot.image().get({ 26, 26 }), inside);
    };
    check(AColor::WHITE, AColor::RED);
    *outline = AColor::GREEN;
    check(AColor::WHITE, AColor::GREEN);
    *fill = AColor::BLUE;
    check(AColor::BLUE, AColor::GREEN);
    panel->setModifier({});
    EXPECT_FALSE(outline->changed);
    EXPECT_FALSE(fill->changed);
}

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

TEST_F(UIInteractionTest, InnerClickableTakesPriorityAndUsesItsOwnCoordinates) {
    auto window = _new<AWindow>("Nested clickables", 120_px, 80_px);
    auto inner = _new<AInteractionSource>();
    auto clicks = _new<AVector<int>>();
    auto contacts = _new<AVector<Interaction>>();
    const auto suffix = Modifier {} | Padding { 8_px } | Clickable {
        .interactionSource = inner,
        .onClick = [clicks] { *clicks << 2; },
    } | Padding { 4_px };
    auto panel = Stacked {
        .modifier = Modifier {} | FixedSize { 80_px, 48_px } | aui::Clickable {
            .interactionSource = source,
            .onClick = [clicks] { *clicks << 1; },
        } | suffix,
    } += {};
    AObject::connect(inner->interaction, panel, [contacts](const Interaction& event) {
        if (event.type == Interaction::PRESS || event.type == Interaction::RELEASE ||
            event.type == Interaction::CANCEL) {
            *contacts << event;
        }
    });
    window->setContents(Centered {} += {
        panel,
    });
    window->show();
    uitest::frame();

    const auto origin = glm::vec2(panel->getPositionInWindow());
    const auto outerPoint = origin + glm::vec2(4, 12);
    const auto innerPoint = origin + glm::vec2(10, 12);
    window->onPointerMove(outerPoint, {});
    EXPECT_TRUE(source->hovered());
    EXPECT_FALSE(inner->hovered());
    window->onPointerPressed({ outerPoint });
    EXPECT_TRUE(source->pressed());
    EXPECT_FALSE(inner->pressed());
    window->onPointerReleased({ outerPoint });

    window->onPointerMove(innerPoint, {});
    EXPECT_FALSE(source->hovered());
    EXPECT_TRUE(inner->hovered());
    window->onPointerPressed({ innerPoint });
    EXPECT_FALSE(source->pressed());
    EXPECT_TRUE(inner->pressed());
    window->onPointerReleased({ innerPoint });
    window->onPointerPressed({ innerPoint });
    window->onPointerReleased({ outerPoint });
    EXPECT_FALSE(inner->pressed());
    panel->click();

    EXPECT_EQ(*clicks, (AVector<int> { 1, 2, 2 }));
    ASSERT_EQ(contacts->size(), 4);
    EXPECT_EQ((*contacts)[0].type, Interaction::PRESS);
    EXPECT_EQ((*contacts)[0].position, glm::vec2(2, 4));
    EXPECT_EQ((*contacts)[1].type, Interaction::RELEASE);
    EXPECT_EQ((*contacts)[3].type, Interaction::CANCEL);
    EXPECT_EQ((*contacts)[3].position, glm::vec2(-4, 4));
}

TEST_F(UIInteractionTest, ReactivePaddingChangesClickableHitBounds) {
    auto window = _new<AWindow>("Clickable padding", 120_px, 80_px);
    auto padding = _new<AProperty<AMetric>>(8_px);
    auto clicks = _new<int>(0);
    auto panel = Stacked {
        .modifier = Modifier {} | FixedSize { 80_px, 48_px } | AUI_REACT(Padding { **padding }) |
                    Clickable { .onClick = [clicks] { ++*clicks; } } | Padding { 8_px },
    } += {};
    auto wrapper = Centered {} += { panel, };
    setContent(*window, wrapper);
    window->show();
    uitest::frame();

    const auto localPoint = panel->getPosition() + glm::ivec2(6, 12);
    const auto point = glm::vec2(panel->getPositionInWindow() + glm::ivec2(6, 12));
    EXPECT_FALSE(wrapper->consumesClick(localPoint));
    window->onPointerPressed({ point });
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 0);

    *padding = 4_px;
    uitest::frame();
    EXPECT_TRUE(wrapper->consumesClick(localPoint));
    window->onPointerPressed({ point });
    window->onPointerReleased({ point });
    EXPECT_EQ(*clicks, 1);
}

TEST_F(UIInteractionTest, IndicationInsidePaddingDrawsAndReceivesEventsInItsOwnBounds) {
    struct Probe final : Indication {
        struct State {
            glm::vec2 origin {};
            glm::vec2 size {};
        };

        Probe(AView&, _<State> state) : state(std::move(state)) {}
        void onInteraction(const Interaction& event) override {
            if (event.type == Interaction::PRESS) {
                state->origin = event.position;
            }
        }
        void draw(IRenderer&, glm::vec2 size) const override { state->size = size; }

        _<State> state;
    };

    auto window = _new<AWindow>("Indication padding", 120_px, 80_px);
    auto state = _new<Probe::State>();
    auto suffix = Modifier { Padding { 7_px, 5_px } };
    suffix.indication<Probe>(state);
    view->setModifier(Modifier {} | FixedSize { 80_px, 48_px } | Clickable { .interactionSource = source } | suffix);
    window->setContents(Centered {} += {
        view,
    });
    window->show();
    uitest::frame();
    EXPECT_EQ(state->size, glm::vec2(70, 34));

    const auto point = glm::vec2(view->getPositionInWindow()) + glm::vec2(11, 12);
    window->onPointerPressed({ point });
    EXPECT_EQ(state->origin, glm::vec2(6, 5));
    window->onPointerReleased({ point });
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

TEST_F(UIInteractionTest, ReplacingBindingDuringReleaseDoesNotActivateEitherHandler) {
    auto oldClicks = _new<int>(0);
    auto newClicks = _new<int>(0);
    view->setModifier(Clickable {
        .interactionSource = source,
        .onClick = [oldClicks] { ++*oldClicks; },
    });
    AObject::connect(view->released, view, [weakView = _weak<AView>(view), newClicks](APointerIndex) {
        if (auto retained = weakView.lock()) {
            retained->setModifier({});
            retained->setModifier(Clickable { .onClick = [newClicks] { ++*newClicks; } });
        }
    });

    view->onPointerPressed({ { 2, 4 } });
    view->onPointerReleased({ { 2, 4 } });
    EXPECT_EQ(*oldClicks, 0);
    EXPECT_EQ(*newClicks, 0);
    EXPECT_FALSE(source->pressed());
    view->click();
    EXPECT_EQ(*newClicks, 1);
}

TEST_F(UIInteractionTest, TabSkipsPassiveSourcesAndActivatesFocusedClickableOnKeyUp) {
    auto window = _new<AWindow>("Keyboard", 200_px, 100_px);
    window->setFocusNextViewOnTab(true);
    int clicks = 0;
    auto action = [&] { ++clicks; };
    auto first = Row { .modifier = Modifier {} | aui::Size { 40_px } | aui::Clickable { .onClick = action } } += {
        Label { .text = "Go" },
    };
    auto second = makeView(View { .modifier = Modifier {} | aui::Size { 40_px } | aui::Clickable { .onClick = action } });
    setContent(*window, Row {} += { view, first, second, });
    window->show();
    uitest::frame();
    window->onKeyDown(AInput::TAB);
    uitest::frame();
    ASSERT_TRUE(first->hasFocus());
    window->onKeyDown(AInput::SPACE);
    window->onKeyRepeat(AInput::SPACE);
    EXPECT_EQ(clicks, 0);
    window->onKeyUp(AInput::SPACE);
    EXPECT_EQ(clicks, 1);
    window->onKeyDown(AInput::RETURN);
    window->onKeyDown(AInput::TAB);
    uitest::frame();
    ASSERT_TRUE(second->hasFocus());
    window->onKeyUp(AInput::RETURN);
    EXPECT_EQ(clicks, 1);
    window->onKeyDown(AInput::RETURN);
    window->onKeyUp(AInput::RETURN);
    EXPECT_EQ(clicks, 2);
    window->onKeyDown(AInput::SPACE);
    second->setEnabled(false);
    second->setEnabled(true);
    window->onKeyUp(AInput::SPACE);
    EXPECT_EQ(clicks, 2);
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
        Counter(AView&, _<int> presses) : presses(std::move(presses)) {}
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
        chain.indication<Counter>(presses);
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
    effect->onPointerReleased({ { 3, 4 } });

    effect->setModifier(Clickable {});
    effect->onPointerPressed({ { 5, 6 } });
    EXPECT_EQ(*presses, 2);
}

TEST_F(UIInteractionTest, SpacerAndOuterClickablePaddingKeepEditorFocus) {
    auto window = _new<AWindow>("Focus", 200_px, 80_px);
    auto editor = makeView(BasicTextField { .modifier = Modifier {} | aui::Size { 40_px } });
    auto spacer = makeView(Spacer { .modifier = Modifier {} | aui::Size { 40_px } });
    int clicks = 0;
    auto action = Row {
        .modifier = Modifier {} | aui::Size { 80_px, 40_px } | aui::Padding { 10_px }
                    | aui::Clickable { .onClick = [&] { ++clicks; } },
    } += {};
    setContent(*window, Row {} += { editor, spacer, action, });
    window->show();
    editor->focus();
    uitest::frame();
    ASSERT_TRUE(editor->hasFocus());

    const auto clickAt = [&](const _<AView>& target, glm::ivec2 offset) {
        const auto point = glm::vec2(target->getPositionInWindow() + offset);
        window->onPointerPressed({ point });
        window->onPointerReleased({ point });
        uitest::frame();
    };
    clickAt(spacer, { 10, 10 });
    EXPECT_TRUE(editor->hasFocus());
    clickAt(action, { 5, 15 });
    EXPECT_TRUE(editor->hasFocus());
    EXPECT_EQ(clicks, 0);
    clickAt(action, { 15, 15 });
    EXPECT_TRUE(action->hasFocus());
    EXPECT_EQ(clicks, 1);
}

TEST_F(UIInteractionTest, PassiveInnerClickableKeepsOuterKeyboardAction) {
    auto window = _new<AWindow>("Keyboard", 120_px, 80_px);
    window->setFocusNextViewOnTab(true);
    int clicks = 0;
    auto button = Row {
        .modifier = Modifier {} | aui::Size { 40_px } | aui::Clickable { .onClick = [&] { ++clicks; } } |
                    Padding { 4_px } | Clickable { .interactionSource = source },
    } += {};
    setContent(*window, button);
    window->show();
    uitest::frame();

    window->onKeyDown(AInput::TAB);
    uitest::frame();
    ASSERT_TRUE(button->hasFocus());
    window->onKeyDown(AInput::RETURN);
    window->onKeyUp(AInput::RETURN);
    EXPECT_EQ(clicks, 1);
    button->click();
    EXPECT_EQ(clicks, 2);
}
