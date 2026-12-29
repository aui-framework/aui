// SPDX-License-Identifier: MPL-2.0
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Ripple.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>

using namespace aui;
using namespace ass;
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
}   // namespace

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
    clock->step(219ms);
    EXPECT_TRUE(clock->hasAnimations());
    view = nullptr;
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(UIRippleTest, ClippedWaveChangesPixelsWithoutReapplyingLayoutProperties) {
    auto window = _new<AWindow>("Ripple", 160_px, 100_px);
    auto view = _new<AView>();
    auto state = _new<RippleState>(200ms);
    auto applications = _new<int>(0);
    auto chain = Modifier {} | FixedSize { 80_px, 40_px } | BackgroundSolidV2 { AColor::BLACK };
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
