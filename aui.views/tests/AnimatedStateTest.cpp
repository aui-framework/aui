// SPDX-License-Identifier: MPL-2.0
#include <AUI/Animator/AnimatedState.h>
#include <AUI/Common/AColor.h>
#include <gtest/gtest.h>

using namespace std::chrono_literals;
using namespace aui;

namespace {
class AnimatedStateTest : public testing::Test {
protected:
    _<AAnimationClock> clock = _new<AAnimationClock>();
    Tween linear { .duration = 200ms, .easing = animation_curves::Linear {} };

    void SetUp() override { clock->setPaused(true); }
};
}   // namespace

TEST_F(AnimatedStateTest, StartsAtTargetAndCanReverseMidFlight) {
    auto target = _new<AProperty<float>>(2.f);
    auto position = animateAsState(AUI_REACT(**target), linear, clock);
    EXPECT_FLOAT_EQ(*position, 2.f);
    EXPECT_FALSE(clock->hasAnimations());
    *target = 10.f;
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*position, 4.f);
    *target = 0.f;
    EXPECT_FLOAT_EQ(*position, 4.f);
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*position, 2.f);
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*position, 0.f);
    EXPECT_FALSE(position.isRunning());
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, RepeatedDestinationDoesNotResetDuration) {
    auto target = _new<AProperty<int>>(0);
    auto position = animateAsState(AUI_REACT(**target > 0 ? 10 : 0), linear, clock);
    *target = 1;
    clock->step(100ms);
    *target = 2;
    clock->step(100ms);
    EXPECT_EQ(*position, 10);
    EXPECT_FALSE(position.isRunning());
}

TEST_F(AnimatedStateTest, DelayedEasingAndExactEndValue) {
    auto target = _new<AProperty<float>>(0.f);
    auto position = animateAsState(AUI_REACT(**target),
        { .duration = 100ms, .delay = 50ms, .easing = [](float x) { return x * x; } }, clock);
    *target = 12.f;
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*position, 0.f);
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*position, 3.f);
    clock->step(200ms);
    EXPECT_FLOAT_EQ(*position, 12.f);
    EXPECT_FALSE(position.isRunning());
}

TEST_F(AnimatedStateTest, ZeroDurationAndCancelledDelay) {
    auto target = _new<AProperty<float>>(0.f);
    auto instant = animateAsState(AUI_REACT(**target), { .duration = 0ms }, clock);
    auto delayed = animateAsState(AUI_REACT(**target), { .duration = 0ms, .delay = 50ms }, clock);
    *target = 1.f;
    EXPECT_FLOAT_EQ(*instant, 1.f);
    EXPECT_FALSE(instant.isRunning());
    EXPECT_FLOAT_EQ(*delayed, 0.f);
    *target = 0.f;
    EXPECT_FALSE(delayed.isRunning());
    *target = 2.f;
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*delayed, 2.f);
}

TEST_F(AnimatedStateTest, SharedClockAndReactiveReads) {
    auto selected = _new<AProperty<bool>>(false);
    auto color = animateAsState(AUI_REACT(**selected ? 0xffffff_rgb : 0x000000_rgb), linear, clock);
    auto radius = animateAsState(AUI_REACT(**selected ? 12_dp : 2_dp), linear, clock);
    APropertyPrecomputed<float> red = AUI_REACT((*color).r);
    EXPECT_FLOAT_EQ(*red, 0.f);
    *selected = true;
    clock->setScale(0.25f);
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*red, 0.5f);
    EXPECT_EQ(*radius, 7_dp);
    clock->step(100ms);
    EXPECT_EQ(*radius, 12_dp);
    EXPECT_FLOAT_EQ(*red, 1.f);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, LastOwnerDisconnectsBothSubscriptions) {
    auto target = _new<AProperty<float>>(0.f);
    {
        auto position = animateAsState(AUI_REACT(**target), linear, clock);
        auto copy = position;
        *target = 4.f;
        clock->step(100ms);
        EXPECT_FLOAT_EQ(*copy, 2.f);
        EXPECT_TRUE(clock->hasAnimations());
    }
    EXPECT_FALSE(clock->hasAnimations());
    *target = 5.f;
    EXPECT_FALSE(target->changed);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, InvalidTimingIsRejected) {
    EXPECT_THROW(clock->step(-1ms), AException);
    EXPECT_THROW(clock->setScale(0.f), AException);
    EXPECT_THROW((void)animateAsState(AUI_REACT(0.f), { .duration = -1ms }, clock), AException);
}

TEST_F(AnimatedStateTest, CubicBezierInvertsTimeAndKeepsLinearTiming) {
    const animation_curves::Standard standard;
    EXPECT_FLOAT_EQ(standard(0.f), 0.f);
    EXPECT_FLOAT_EQ(standard(1.f), 1.f);
    EXPECT_NEAR(standard(0.5f), 0.77556f, 0.00001f);
    const animation_curves::CubicBezier diagonal({ 0.2f, 0.2f }, { 0.75f, 0.75f });
    for (int i = 0; i <= 100; ++i) {
        const float t = i / 100.f;
        EXPECT_FLOAT_EQ(diagonal(t), animation_curves::Linear {}(t));
    }
}

TEST_F(AnimatedStateTest, ResumeAdvancesOnUiThreadUntilIdle) {
    auto target = _new<AProperty<float>>(0.f);
    auto value = animateAsState(AUI_REACT(**target), { .duration = 32ms }, clock);
    *target = 1.f;
    clock->setPaused(false);
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (value.isRunning() && std::chrono::steady_clock::now() < deadline) {
        AThread::processMessages();
        AThread::sleep(1ms);
    }
    EXPECT_FLOAT_EQ(*value, 1.f);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, SpringKeepsVelocityAcrossInterruptions) {
    auto target = _new<AProperty<float>>(0.f);
    auto value = animateAsState(AUI_REACT(**target), Spring { .stiffness = 100.f }, clock);
    auto receiver = _new<AObject>();
    int completed = 0;
    AObject::connect(value.finished(), receiver, [&](float result) {
        ++completed;
        EXPECT_FLOAT_EQ(result, 0.f);
    });
    *target = 10.f;
    clock->step(100ms);
    EXPECT_NEAR(*value, 10.f * (1.f - 2.f / std::exp(1.f)), 0.0001f);
    const auto turn = *value;
    *target = 0.f;
    EXPECT_EQ(value.targetValue(), 0.f);
    EXPECT_FLOAT_EQ(*value, turn);
    clock->step(1ms);
    EXPECT_GT(*value, turn);
    EXPECT_EQ(completed, 0);
    clock->step(3s);
    EXPECT_FLOAT_EQ(*value, 0.f);
    EXPECT_FALSE(value.isRunning());
    EXPECT_EQ(completed, 1);
}

TEST_F(AnimatedStateTest, SpringCanOvershootAndSettleInTheTargetUnit) {
    auto target = _new<AProperty<AMetric>>(0_px);
    auto value = animateAsState(AUI_REACT(**target), Spring { .stiffness = 100.f, .dampingRatio = 0.5f }, clock);
    *target = 12_dp;
    clock->step(360ms);
    EXPECT_GT(value.value().getValueDp(), 12.f);
    *target = 6_pt;
    clock->step(5s);
    EXPECT_EQ(value.value().getUnit(), AMetric::T_PT);
    EXPECT_EQ(*value, 6_pt);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, OverdampedSpringIsIndependentOfFrameRate) {
    auto target = _new<AProperty<int>>(0);
    auto otherClock = _new<AAnimationClock>();
    otherClock->setPaused(true);
    Spring spring { .dampingRatio = 2.f };
    auto a = animateAsState(AUI_REACT(**target), spring, clock);
    auto b = animateAsState(AUI_REACT(**target), spring, otherClock);
    *target = 100;
    for (int i = 0; i < 10; ++i) {
        clock->step(16ms);
    }
    otherClock->step(160ms);
    EXPECT_EQ(*a, *b);
    EXPECT_GT(*a, 0);
    EXPECT_LT(*a, 100);
    otherClock->step(5s);
    EXPECT_EQ(*b, 100);
    EXPECT_FALSE(b.isRunning());
}

TEST_F(AnimatedStateTest, ReverseKeyframesAndDelayedSnap) {
    auto target = _new<AProperty<float>>(0.f);
    auto pulse = animateAsState(AUI_REACT(**target), Tween {
        .duration = 100ms,
        .easing = Keyframes { { 0.5f, 0.8f } },
        .iterations = 2,
        .repeatMode = RepeatMode::REVERSE,
    }, clock);
    auto snap = animateAsState(AUI_REACT(**target), Snap { .delay = 100ms }, clock);
    *target = 10.f;
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*pulse, 8.f);
    EXPECT_FLOAT_EQ(*snap, 0.f);
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*pulse, 10.f);
    EXPECT_FLOAT_EQ(*snap, 10.f);
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*pulse, 8.f);
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*pulse, 0.f);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, RejectsInvalidAnimationSpecs) {
    EXPECT_THROW((void)animateAsState(AUI_REACT(0.f), Spring { .stiffness = 0 }, clock), AException);
    EXPECT_THROW((void)animateAsState(AUI_REACT(0.f), Spring { .dampingRatio = -1 }, clock), AException);
    EXPECT_THROW((void)animateAsState(AUI_REACT(0.f), Tween { .iterations = 0 }, clock), AException);
    EXPECT_THROW((void)(Keyframes { { 0.7f, 1.f }, { 0.5f, 0.f } }), AException);
}

TEST_F(AnimatedStateTest, IndefiniteRepeatRunsUntilLastOwnerDropsIt) {
    auto target = _new<AProperty<float>>(0.f);
    linear.duration = 1ms;
    linear.iterations = Tween::FOREVER;
    {
        auto progress = animateAsState(AUI_REACT(**target), linear, clock);
        *target = 1.f;
        clock->step(1ms * Tween::FOREVER + 500us);
        EXPECT_TRUE(progress.isRunning());
        EXPECT_FLOAT_EQ(*progress, 0.5f);
    }
    EXPECT_FALSE(clock->hasAnimations());
}
