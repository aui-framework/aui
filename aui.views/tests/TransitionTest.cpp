// SPDX-License-Identifier: MPL-2.0
#include <AUI/Animator/Transition.h>
#include <AUI/Common/AColor.h>
#include <gtest/gtest.h>

using namespace std::chrono_literals;
using namespace aui;

namespace {
class TransitionTest : public testing::Test {
protected:
    _<AAnimationClock> clock = _new<AAnimationClock>();
    Tween linear { .duration = 200ms, .easing = animation_curves::Linear {} };

    void SetUp() override { clock->setPaused(true); }
};
}   // namespace

TEST_F(TransitionTest, TimingCanDependOnTheStateChange) {
    auto state = _new<AProperty<int>>(0);
    auto transition = updateTransition(AUI_REACT(**state), clock);
    auto alpha = transition.animate([](int phase) { return float(phase); }, [](int from, int to) {
        return Tween { .duration = from < to ? 200ms : 80ms, .easing = animation_curves::Linear {} };
    });
    *state = 1;
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*alpha, 0.5f);
    clock->step(100ms);
    *state = 0;
    clock->step(40ms);
    EXPECT_FLOAT_EQ(*alpha, 0.5f);
    clock->step(40ms);
    EXPECT_FALSE(transition.isRunning());
}

TEST_F(TransitionTest, OneDestinationDrivesSeveralDurations) {
    auto pressed = _new<AProperty<bool>>(false);
    auto reads = _new<int>(0);
    auto transition = updateTransition(AUI_REACT((++*reads, **pressed)), clock);
    auto color = transition.animate([](bool down) { return down ? AColor::WHITE : AColor::BLACK; }, linear);
    auto radius = transition.animate([](bool down) { return down ? 4_dp : 16_dp; }, Tween { .duration = 100ms });
    APropertyPrecomputed<bool> running = AUI_REACT(transition.isRunning());
    APropertyPrecomputed<bool> settled = AUI_REACT(transition.currentState());
    EXPECT_FALSE(*running);
    EXPECT_EQ(*reads, 1);
    *pressed = true;
    EXPECT_TRUE(transition.targetState());
    EXPECT_TRUE(*running);
    EXPECT_FALSE(*settled);
    clock->step(100ms);
    EXPECT_FALSE(radius.isRunning());
    EXPECT_EQ(*radius, 4_dp);
    EXPECT_FLOAT_EQ(color.value().r, 0.5f);
    EXPECT_TRUE(*running);
    EXPECT_FALSE(*settled);
    clock->step(100ms);
    EXPECT_FALSE(*running);
    EXPECT_TRUE(*settled);
    EXPECT_EQ(*reads, 2);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(TransitionTest, InterruptionsKeepCurrentValuesAndWaitForTheNewDestination) {
    enum class Mode { IDLE, FOCUSED, PRESSED };
    auto target = _new<AProperty<Mode>>(Mode::IDLE);
    auto transition = updateTransition(AUI_REACT(**target), clock);
    auto alpha = transition.animate([](Mode state) { return state == Mode::IDLE ? 0.f : 1.f; }, linear);
    auto offset = transition.animate([](Mode state) { return state == Mode::PRESSED ? 8.f : 0.f; }, linear);
    *target = Mode::PRESSED;
    clock->step(100ms);
    *target = Mode::FOCUSED;
    EXPECT_FLOAT_EQ(*alpha, 0.5f);
    EXPECT_FLOAT_EQ(*offset, 4.f);
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*alpha, 1.f);
    EXPECT_FLOAT_EQ(*offset, 2.f);
    EXPECT_EQ(transition.targetState(), Mode::FOCUSED);
    EXPECT_EQ(transition.currentState(), Mode::IDLE);
    clock->step(100ms);
    EXPECT_EQ(transition.currentState(), Mode::FOCUSED);
    EXPECT_FALSE(transition.isRunning());
}

TEST_F(TransitionTest, SettlesOnImmediateAndUnchangedValues) {
    auto mode = _new<AProperty<int>>(0);
    Transition<int> transition(AUI_REACT(**mode), clock);
    *mode = 1;
    EXPECT_EQ(transition.currentState(), 1);
    auto immediate = transition.animate([](int state) { return state * 2; }, Snap {});
    auto constant = transition.animate([](int) { return 12_dp; }, Spring {});
    *mode = 2;
    EXPECT_EQ(*immediate, 4);
    EXPECT_EQ(*constant, 12_dp);
    EXPECT_EQ(transition.currentState(), 2);
    EXPECT_FALSE(transition.isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(TransitionTest, DroppingLastRunningPropertySettlesTheGroup) {
    auto pressed = _new<AProperty<bool>>(false);
    auto transition = updateTransition(AUI_REACT(**pressed), clock);
    auto alias = transition;
    {
        auto radius = alias.animate([](bool down) { return down ? 4_dp : 16_dp; }, Spring {});
        *pressed = true;
        clock->step(30ms);
        EXPECT_TRUE(radius.isRunning());
        EXPECT_TRUE(transition.isRunning());
        EXPECT_FALSE(transition.currentState());
    }
    EXPECT_FALSE(transition.isRunning());
    EXPECT_TRUE(alias.currentState());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(TransitionTest, PropertiesKeepTheTargetAliveAfterComponentConstruction) {
    auto selected = _new<AProperty<bool>>(false);
    {
        auto offset = updateTransition(AUI_REACT(**selected), clock)
                          .animate([](bool active) { return active ? 20.f : 0.f; }, linear);
        *selected = true;
        clock->step(50ms);
        EXPECT_FLOAT_EQ(*offset, 5.f);
        EXPECT_TRUE(clock->hasAnimations());
    }
    EXPECT_FALSE(clock->hasAnimations());
    *selected = false;
    EXPECT_FALSE(clock->hasAnimations());
    EXPECT_THROW((void)updateTransition(AUI_REACT(**selected), nullptr), AException);
}

TEST_F(TransitionTest, SamplesOneStartTimeEvenIfMappingTakesTime) {
    auto selected = _new<AProperty<bool>>(false);
    auto transition = updateTransition(AUI_REACT(**selected), clock);
    auto slow = transition.animate([timeline = clock](bool active) {
        if (active) {
            timeline->step(30ms);
        }
        return active ? 100.f : 0.f;
    }, linear);
    auto fast = transition.animate([](bool active) { return active ? 50.f : 0.f; }, linear);
    *selected = true;
    clock->step(70ms);
    EXPECT_FLOAT_EQ(*slow, 50.f);
    EXPECT_FLOAT_EQ(*fast, 25.f);
}
