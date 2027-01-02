// SPDX-License-Identifier: MPL-2.0
#include <AUI/Animator/AnimatedState.h>
#include <AUI/Common/AColor.h>
#include <AUI/Thread/AAsyncHolder.h>
#include <thread>
#include <gtest/gtest.h>

using namespace std::chrono_literals;
using namespace aui;

namespace {
template <class T>
concept CanObserveFinish = requires(T&& state) { std::forward<T>(state).finished(); };

template <class T>
concept CanObserveChanges = requires(T&& state) { std::forward<T>(state).changed(); };

static_assert(CanObserveFinish<const AnimatedState<float>&> && !CanObserveFinish<AnimatedState<float>>);
static_assert(CanObserveChanges<Animatable<float>&> && !CanObserveChanges<Animatable<float>>);
static_assert(std::same_as<decltype(std::declval<const AnimatedState<float>&>().value()), const float&>);
static_assert(std::same_as<decltype(std::declval<AnimatedState<float>>().value()), float>);
static_assert(std::same_as<decltype(*std::declval<AnimatedState<float>>()), float>);
static_assert(std::same_as<decltype(std::declval<const AnimatedState<float>>().targetValue()), float>);

class AnimatedStateTest : public testing::Test {
protected:
    _<AAnimationClock> clock = _new<AAnimationClock>();
    Tween linear { .duration = 200ms, .easing = animation_curves::Linear {} };

    void SetUp() override { clock->setPaused(true); }
};
}   // namespace

TEST_F(AnimatedStateTest, TemporaryReturnsSnapshotWithoutMovingFromSharedAnimation) {
    auto target = _new<AProperty<float>>(2.f);
    auto state = animateAsState(AUI_REACT(**target), linear, clock);
    const auto& snapshot = AnimatedState(state).value();
    *target = 10.f;
    clock->step(200ms);
    EXPECT_FLOAT_EQ(snapshot, 2.f);
    EXPECT_FLOAT_EQ(state.value(), 10.f);
}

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

TEST_F(AnimatedStateTest, ImperativeAnimationsReportInterruptionAndCompletion) {
    Animatable<float> alpha(0.f, clock);
    auto first = alpha.animateTo(1.f, linear);
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*alpha, 0.5f);
    auto second = alpha.animateTo(0.f, linear);
    ASSERT_TRUE(first.hasResult());
    EXPECT_FALSE(*first);
    clock->step(100ms);
    EXPECT_FLOAT_EQ(*alpha, 0.25f);
    alpha.stop();
    ASSERT_TRUE(second.hasResult());
    EXPECT_FALSE(*second);
    EXPECT_FALSE(clock->hasAnimations());
    EXPECT_FLOAT_EQ(*alpha, 0.25f);

    auto third = alpha.animateTo(1.f, linear);
    alpha.snapTo(0.f);
    ASSERT_TRUE(third.hasResult());
    EXPECT_FALSE(*third);
    EXPECT_FLOAT_EQ(*alpha, 0.f);
    auto last = alpha.animateTo(1.f, linear);
    clock->step(200ms);
    ASSERT_TRUE(last.hasResult());
    EXPECT_TRUE(*last);
    EXPECT_FLOAT_EQ(*alpha, 1.f);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, SharedStartTimeSamplesPastAndFuturePhases) {
    Animatable<float> alpha(0.f, clock);
    auto start = clock->now();
    clock->step(100ms);
    auto first = alpha.animateToAt(start, 1.f, linear);
    EXPECT_FLOAT_EQ(*alpha, 0.5f);
    clock->step(100ms);
    ASSERT_TRUE(first.hasValue());
    EXPECT_TRUE(*first);

    auto delayed = alpha.animateToAt(start + 300ms, 0.f, linear);
    clock->step(50ms);
    EXPECT_FLOAT_EQ(*alpha, 1.f);
    clock->step(250ms);
    ASSERT_TRUE(delayed.hasValue());
    EXPECT_TRUE(*delayed);
    EXPECT_FLOAT_EQ(*alpha, 0.f);

    auto elapsed = alpha.animateToAt(start, 1.f, linear);
    ASSERT_TRUE(elapsed.hasValue());
    EXPECT_TRUE(*elapsed);
    EXPECT_FLOAT_EQ(*alpha, 1.f);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, DestroyingAnAnimatableResolvesItsWaiter) {
    auto alpha = _new<Animatable<float>>(0.f, clock);
    auto result = alpha->animateTo(1.f, linear);
    alpha = nullptr;
    ASSERT_TRUE(result.hasResult());
    EXPECT_FALSE(*result);
    EXPECT_FALSE(clock->hasAnimations());
}

namespace {
AFuture<bool> pulse(_<Animatable<float>> alpha, Tween spec) {
    if (!co_await alpha->animateTo(1.f, spec)) {
        co_return false;
    }
    co_return co_await alpha->animateTo(0.f, spec);
}
}   // namespace

TEST_F(AnimatedStateTest, AwaitResumesOnTheUiThreadAndRespectsInterruption) {
    auto alpha = _new<Animatable<float>>(0.f, clock);
    auto first = pulse(alpha, linear).start(Resume::IMMEDIATE);
    clock->step(200ms);
    EXPECT_FLOAT_EQ(**alpha, 1.f);
    EXPECT_EQ(alpha->targetValue(), 0.f);
    clock->step(200ms);
    ASSERT_TRUE(first.hasResult());
    EXPECT_TRUE(*first);
    EXPECT_FLOAT_EQ(**alpha, 0.f);

    auto second = pulse(alpha, linear).start(Resume::IMMEDIATE);
    alpha->snapTo(0.5f);
    ASSERT_TRUE(second.hasResult());
    EXPECT_FALSE(*second);
    EXPECT_FLOAT_EQ(**alpha, 0.5f);
    EXPECT_FALSE(clock->hasAnimations());
}

TEST_F(AnimatedStateTest, HolderStartsSequenceAndCarriesUnusedFrameTimeIntoNextTween) {
    auto alpha = _new<Animatable<float>>(0.f, clock);
    AAsyncHolder animations(Resume::IMMEDIATE);
    animations << pulse(alpha, linear);
    EXPECT_TRUE(alpha->isRunning());
    clock->step(300ms);
    EXPECT_FLOAT_EQ(**alpha, 0.5f);
    EXPECT_FALSE(animations.empty());
    clock->step(100ms);
    EXPECT_FLOAT_EQ(**alpha, 0.f);
    EXPECT_TRUE(animations.empty());
}

TEST_F(AnimatedStateTest, SameFrameCompletionSupportsAllAndThen) {
    auto first = _new<Animatable<float>>(0.f, clock);
    auto second = _new<Animatable<float>>(0.f, clock);
    auto both = AFuture<>::all(pulse(first, linear).start(Resume::IMMEDIATE), pulse(second, linear).start(Resume::IMMEDIATE))
        .then([](const auto& values) { return std::get<0>(values) && std::get<1>(values); });
    clock->step(200ms);
    EXPECT_FALSE(both.hasResult());
    clock->step(200ms);
    ASSERT_TRUE(both.hasValue());
    EXPECT_TRUE(*both);
}

TEST_F(AnimatedStateTest, DroppingTaskPreventsNextPhase) {
    auto alpha = _new<Animatable<float>>(0.f, clock);
    {
        auto task = pulse(alpha, linear).start(Resume::IMMEDIATE);
        EXPECT_FALSE(task.hasResult());
    }
    clock->step(200ms);
    EXPECT_FLOAT_EQ(**alpha, 1.f);
    EXPECT_FALSE(clock->hasAnimations());
}

static AFuture<std::thread::id> resumeThread(AFuture<> pending) {
    co_await std::move(pending);
    co_return std::this_thread::get_id();
}

TEST_F(AnimatedStateTest, ImmediateResumeReturnsToItsThreadAfterWorkerCompletion) {
    auto [pending, resolver] = impl::future::Access::pending<void>();
    auto task = resumeThread(std::move(pending)).start(Resume::IMMEDIATE);
    std::thread worker([resolver] { resolver.supplyValue(); });
    worker.join();
    EXPECT_FALSE(task.hasResult());
    AThread::processMessages();
    ASSERT_TRUE(task.hasValue());
    EXPECT_EQ(*task, std::this_thread::get_id());
}
