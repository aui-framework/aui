// SPDX-License-Identifier: MPL-2.0
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/FixedSize.h>
#include "../material/Ripple.h"
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/Render/ABrush.h>
#include <AUI/Render/IRenderer.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>

using namespace aui;
using namespace ass;
using material::Ripple;
using material::RippleState;
using namespace std::chrono_literals;

namespace {
class UIRippleTest : public testing::UITest {
protected:
    _<AAnimationClock> clock;

    void SetUp() override {
        UITest::SetUp();
        clock = AAnimationClock::current();
        clock->setPaused(true);
    }

    void TearDown() override {
        clock->setPaused(false);
        UITest::TearDown();
    }

    static void press(const _<AView>& view, glm::vec2 point) {
        view->onPointerPressed({ .position = point, .pointerIndex = APointerIndex::button(AInput::LBUTTON) });
    }
};

class RepaintProbe final : public AView {
public:
    bool repaintRequested() const { return mRedrawRequested; }
};

struct CancelOnChange final : react::DependencyObserver {
    _<RippleState> state = _new<RippleState>();
    void invalidate() override { state->cancel(); }
};

struct DropOnChange final : react::DependencyObserver {
    _<RippleState> state = _new<RippleState>();
    void invalidate() override { state = nullptr; }
};
}   // namespace

TEST_F(UIRippleTest, PaintAndIndicationShareAFrameAndDetachOnReplacement) {
    auto window = _new<AWindow>("Paint and wave", 160_px, 100_px);
    auto view = _new<RepaintProbe>();
    auto state = _new<RippleState>();
    auto color = _new<AProperty<AColor>>(AColor::BLACK);
    auto chain = Modifier {} | FixedSize { 80_px, 40_px }
               | AUI_REACT(SolidFill { **color }) | Ripple { .state = state };
    view->setModifier(std::move(chain));
    window->setContents(Centered {} += {
                            view,
                        });
    window->show();
    uitest::frame();
    ASSERT_FALSE(view->repaintRequested());
    state->trigger();
    EXPECT_TRUE(view->repaintRequested());
    uitest::frame();
    clock->step(100ms);
    EXPECT_TRUE(view->repaintRequested());
    uitest::frame();
    *color = AColor::WHITE;
    EXPECT_TRUE(view->repaintRequested());
    uitest::frame();
    state->cancel();
    EXPECT_TRUE(view->repaintRequested());
    view->setModifier(FixedSize { 80_px, 40_px });
    uitest::frame();
    state->trigger();
    *color = AColor::BLACK;
    EXPECT_FALSE(view->repaintRequested());
}

TEST_F(UIRippleTest, PressUsesLocalCoordinatesAndCanRestart) {
    auto state = _new<RippleState>(200ms);
    auto view = _new<AView>();
    view->setModifier(Ripple { .state = state });
    view->onPointerPressed({ .position = { 4, 8 }, .pointerIndex = APointerIndex::button(AInput::RBUTTON) });
    EXPECT_FALSE(state->isRunning());
    press(view, { 8, 12 });
    ASSERT_TRUE(state->origin());
    EXPECT_EQ(*state->origin(), glm::vec2(8, 12));
    clock->step(100ms);
    EXPECT_FLOAT_EQ(state->progress(), 0.5f);
    state->trigger();
    EXPECT_FALSE(state->origin());
    EXPECT_FLOAT_EQ(state->progress(), 0.f);
    clock->step(200ms);
    EXPECT_FALSE(state->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, AReusedModifierAllocatesIndependentWavesOnDemand) {
    Modifier chain = Modifier {} | FixedSize { 40_px } | Modifier { Ripple {} };
    auto first = _new<AView>();
    auto second = _new<AView>();
    first->setModifier(chain);
    second->setModifier(chain);
    EXPECT_FALSE(clock->hasAnimations());
    press(first, { 5, 5 });
    clock->step(200ms);
    press(second, { 20, 20 });
    clock->step(120ms);
    EXPECT_TRUE(clock->hasAnimations());
    second->onClickPrevented();
    second->setModifier({});
    EXPECT_FALSE(clock->hasAnimations());
    press(second, { 10, 10 });
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ReplacingTheControllerDetachesTheOldState) {
    auto first = _new<RippleState>();
    auto second = _new<RippleState>();
    auto view = _new<AView>();
    view->setModifier(Ripple { .state = first });
    view->setModifier(Ripple { .state = second });
    press(view, { 10, 10 });
    EXPECT_FALSE(first->isRunning());
    EXPECT_TRUE(second->isRunning());
    second->cancel();
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ReplacementKeepsTheWaveAndDestructionCancelsIt) {
    auto view = _new<AView>();
    view->setModifier(Ripple {});
    press(view, { 3, 5 });
    clock->step(100ms);
    view->setModifier(Ripple { .color = AColor::RED });
    EXPECT_TRUE(clock->hasAnimations());
    clock->step(124ms);
    EXPECT_TRUE(clock->hasAnimations());
    view = nullptr;
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ALongPressHoldsTheWaveWithoutTickingUntilRelease) {
    auto wave = _new<RippleState>();
    auto view = _new<AView>();
    view->setModifier(Ripple { .state = wave });
    press(view, { 4, 8 });
    clock->step(2s);
    ASSERT_TRUE(wave->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
    view->onPointerReleased({ { 4, 8 } });
    clock->step(149ms);
    EXPECT_TRUE(wave->isRunning());
    clock->step(1ms);
    EXPECT_FALSE(wave->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, AQuickTapFinishesExpansionBeforeFadeOut) {
    auto wave = _new<RippleState>();
    auto view = _new<AView>();
    view->setModifier(Ripple { .state = wave });
    press(view, { 4, 8 });
    clock->step(25ms);
    view->onPointerReleased({ { 4, 8 } });
    clock->step(349ms);
    EXPECT_TRUE(wave->isRunning());
    clock->step(1ms);
    EXPECT_FALSE(wave->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, DelayedFrameAndSmallFramesReachTheSameFadePosition) {
    auto wave = _new<RippleState>();
    wave->trigger();
    clock->step(300ms);
    const auto delayed = wave->progress();
    EXPECT_NEAR(delayed, 0.8f, 0.001f);
    wave->trigger();
    for (int i = 0; i < 12; ++i) {
        clock->step(25ms);
    }
    EXPECT_NEAR(wave->progress(), delayed, 0.001f);
    clock->step(75ms);
    EXPECT_FALSE(wave->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, DestructionDuringFadeOutDisconnectsTheLastMotion) {
    auto wave = _new<RippleState>();
    wave->trigger();
    clock->step(260ms);
    ASSERT_TRUE(clock->hasAnimations());
    wave = nullptr;
    EXPECT_FALSE(clock->hasAnimations());
    clock->step(1s);
}

TEST_F(UIRippleTest, CancelledGestureFadesButExplicitCancelClearsImmediately) {
    auto wave = _new<RippleState>();
    wave->onInteraction({ .type = Interaction::PRESS }, std::nullopt);
    wave->onInteraction({ .type = Interaction::CANCEL }, std::nullopt);
    clock->step(300ms);
    EXPECT_NEAR(wave->progress(), 0.8f, 0.001f);
    wave->cancel();
    EXPECT_FALSE(wave->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ASecondPressLetsTheFirstWaveFinishWithoutReleasingTheSecond) {
    auto wave = _new<RippleState>();
    auto first = APointerIndex::button(AInput::LBUTTON);
    auto second = APointerIndex::button(AInput::RBUTTON);
    wave->onInteraction({ .type = Interaction::PRESS, .pointerIndex = first }, glm::vec2(4, 8));
    clock->step(225ms);
    wave->onInteraction({ .type = Interaction::PRESS, .pointerIndex = second }, glm::vec2(40, 8));
    wave->onInteraction({ .type = Interaction::RELEASE, .pointerIndex = first }, std::nullopt);
    clock->step(400ms);
    EXPECT_TRUE(wave->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
    EXPECT_EQ(*wave->origin(), glm::vec2(40, 8));
    wave->onInteraction({ .type = Interaction::RELEASE, .pointerIndex = second }, std::nullopt);
    clock->step(150ms);
    EXPECT_FALSE(wave->isRunning());
}

TEST_F(UIRippleTest, CompletedWavesReleaseTheirAnimationClock) {
    auto state = _new<RippleState>();
    const auto idleOwners = clock.use_count();
    for (int i = 0; i < 10; ++i) {
        state->onInteraction({ .type = Interaction::PRESS }, glm::vec2(i, 8));
        clock->step(10ms);
    }
    state->onInteraction({ .type = Interaction::RELEASE }, std::nullopt);
    clock->step(1s);
    EXPECT_FALSE(state->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
    EXPECT_EQ(clock.use_count(), idleOwners);
    EXPECT_EQ(*state->origin(), glm::vec2(9, 8));
}

TEST_F(UIRippleTest, DestroyWhileWaitingForRelease) {
    auto wave = _new<RippleState>();
    wave->onInteraction({ .type = Interaction::PRESS }, std::nullopt);
    clock->step(225ms);
    EXPECT_TRUE(wave->isRunning());
    wave = nullptr;
    clock->step(1s);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ASecondContactDoesNotEraseTheFirstWave) {
    auto window = _new<AWindow>("Two waves", 160_px, 100_px);
    auto view = _new<AView>();
    auto state = _new<RippleState>();
    view->setModifier(Modifier {} | FixedSize { 100_px, 40_px } | SolidFill { AColor::BLACK }
                      | Ripple { .color = AColor::WHITE, .state = state });
    window->setContents(Centered {} += {
                            view,
                        });
    window->show();
    uitest::frame();
    auto brightness = [&] {
        uitest::frame();
        return ScreenshotAnalyzer::makeScreenshot().clip(view).clip({ 8, 20 }, { 2, 2 }).averageColor().r;
    };
    state->onInteraction({ .type = Interaction::PRESS }, glm::vec2(8, 20));
    clock->step(225ms);
    EXPECT_GT(brightness(), 0.95f);
    state->onInteraction({ .type = Interaction::PRESS }, glm::vec2(92, 20));
    clock->step(30ms);
    EXPECT_NEAR(brightness(), 0.8f, 0.04f);
    state->cancel();
    EXPECT_LT(brightness(), 0.05f);
}

TEST_F(UIRippleTest, ClippedWaveChangesPixelsWithoutReapplyingLayoutProperties) {
    auto window = _new<AWindow>("Ripple", 160_px, 100_px);
    auto view = _new<AView>();
    auto state = _new<RippleState>(200ms);
    auto applications = _new<int>(0);
    auto chain = Modifier {} | FixedSize { 80_px, 40_px } | SolidFill { AColor::BLACK };
    chain.then([applications](AView&) { ++*applications; });
    view->setModifier(std::move(chain) | Ripple { .color = AColor::WHITE, .radius = 12_px, .state = state });
    window->setContents(Centered {} += {
                            view,
                        });
    window->show();
    uitest::frame();
    const auto initialApplications = *applications;
    auto red = [&](glm::uvec2 point) {
        return ScreenshotAnalyzer::makeScreenshot().clip(view).clip(point, { 2, 2 }).averageColor().r;
    };
    EXPECT_LT(red({ 15, 20 }), 0.05f);
    state->trigger(glm::vec2(15, 20));
    clock->step(50ms);
    uitest::frame();
    EXPECT_GT(red({ 15, 20 }), 0.5f);
    EXPECT_LT(red({ 0, 0 }), 0.05f);
    EXPECT_LT(red({ 75, 20 }), 0.05f);
    clock->step(150ms);
    uitest::frame();
    EXPECT_LT(red({ 15, 20 }), 0.05f);
    EXPECT_EQ(*applications, initialApplications);
}

TEST_F(UIRippleTest, CancelStopsOverlappingWavesAndAllowsAnotherPress) {
    auto state = _new<RippleState>();
    const auto idleOwners = clock.use_count();
    for (int i = 0; i < 3; ++i) {
        state->onInteraction({ .type = Interaction::PRESS }, glm::vec2(i, 8));
        clock->step(100ms);
    }
    state->cancel();
    EXPECT_FALSE(state->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
    EXPECT_EQ(clock.use_count(), idleOwners);
    state->trigger();
    clock->step(375ms);
    EXPECT_FALSE(state->isRunning());
    EXPECT_EQ(clock.use_count(), idleOwners);
}

TEST_F(UIRippleTest, ObserverCanCancelDuringWaveInsertion) {
    CancelOnChange observer;
    {
        react::DependencyObserverScope reads(&observer);
        EXPECT_FALSE(observer.state->isRunning());
    }
    observer.state->trigger();
    EXPECT_FALSE(observer.state->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ObserverCanCancelDuringQuickRelease) {
    CancelOnChange observer;
    observer.state->onInteraction({ .type = Interaction::PRESS }, std::nullopt);
    {
        react::DependencyObserverScope reads(&observer);
        EXPECT_FLOAT_EQ(observer.state->progress(), 0.f);
    }
    observer.state->onInteraction({ .type = Interaction::RELEASE }, std::nullopt);
    EXPECT_FALSE(observer.state->isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ReplacingWaveCanReleaseLastControllerOwner) {
    DropOnChange observer;
    observer.state->trigger();
    {
        react::DependencyObserverScope reads(&observer);
        EXPECT_TRUE(observer.state->isRunning());
    }
    observer.state->trigger();
    EXPECT_FALSE(observer.state);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, SecondPressCanReleaseLastControllerOwner) {
    DropOnChange observer;
    observer.state->onInteraction({ .type = Interaction::PRESS }, std::nullopt);
    {
        react::DependencyObserverScope reads(&observer);
        EXPECT_FLOAT_EQ(observer.state->progress(), 0.f);
    }
    observer.state->onInteraction({ .type = Interaction::PRESS }, std::nullopt);
    EXPECT_FALSE(observer.state);
    EXPECT_FALSE(clock->hasAnimations());
}

namespace {
class RippleSourceTest : public UIRippleTest {
protected:
    _<AInteractionSource> source = _new<AInteractionSource>();
    _<AView> view = _new<AView>();
    _<AView> effect = _new<AView>();

    void SetUp() override {
        UIRippleTest::SetUp();
        view->setModifier(Clickable { .interactionSource = source });
    }

    void TearDown() override {
        effect = nullptr;
        view = nullptr;
        UIRippleTest::TearDown();
    }
};
}   // namespace

TEST_F(RippleSourceTest, ObservesAnotherSurfaceAndCancelsWithTheGesture) {
    auto ripple = _new<RippleState>(375ms, clock);
    auto listener = Modifier { Ripple { .state = ripple } } | Modifier { Clickable { .interactionSource = source } };
    effect->setModifier(listener);
    effect->setModifier(listener);
    view->onPointerPressed({ { 6, 8 } });
    ASSERT_TRUE(ripple->isRunning());
    EXPECT_EQ(*ripple->origin(), glm::vec2(6, 8));
    view->onPointerReleased({ { 15, 20 }, {}, false });
    EXPECT_TRUE(ripple->isRunning());
    clock->step(375ms);
    EXPECT_FALSE(ripple->isRunning());
    effect->setModifier({});
    view->onPointerPressed({ { 1, 3 } });
    EXPECT_FALSE(ripple->isRunning());
}

TEST_F(RippleSourceTest, PassiveIndicationMapsParentCoordinatesAndSwitchesSources) {
    auto wave = _new<RippleState>();
    auto observe = [&](const _<AInteractionSource>& target, Ripple::Origin origin) {
        effect->setModifier(Ripple { .state = wave, .interactionSource = target, .origin = origin });
    };
    effect->setPosition({ 3, 5 });
    observe(source, Ripple::Origin::PARENT_CONTACT);
    effect->onPointerPressed({ { 1, 1 } });
    EXPECT_FALSE(wave->isRunning());
    EXPECT_FALSE(source->pressed());
    effect->onPointerReleased({ { 1, 1 } });
    view->onPointerPressed({ { 9, 15 } });
    ASSERT_TRUE(wave->origin());
    EXPECT_EQ(*wave->origin(), glm::vec2(6, 10));
    view->onPointerReleased({ { 9, 15 } });
    wave->cancel();

    auto other = _new<AInteractionSource>();
    observe(other, Ripple::Origin::CENTER);
    view->onPointerPressed({ { 7, 7 } });
    EXPECT_FALSE(wave->isRunning());
    view->onPointerReleased({ { 7, 7 } });
    view->setModifier(Clickable { .interactionSource = other });
    view->onPointerPressed({ { 9, 15 } });
    EXPECT_TRUE(wave->isRunning());
    EXPECT_FALSE(wave->origin());
    view->onPointerReleased({ { 9, 15 } });
}

TEST_F(RippleSourceTest, DetachingPassiveSurfaceEndsTheHeldWave) {
    auto wave = _new<RippleState>(375ms, clock);
    effect->setModifier(Ripple { .state = wave, .interactionSource = source });
    view->onPointerPressed({ { 9, 15 } });
    clock->step(225ms);
    ASSERT_TRUE(wave->isRunning());
    effect->setModifier({});
    EXPECT_TRUE(source->pressed());
    clock->step(150ms);
    EXPECT_FALSE(wave->isRunning());
    view->onPointerReleased({ { 9, 15 } });
}
