// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/AAnimationClock.h>
#include <AUI/Animator/AnimationSpec.h>
#include <AUI/Animator/Curves/linear.h>
#include <AUI/Thread/AFuture.h>
#include <AUI/Util/AMetric.h>
#include <utility>
#include <variant>

namespace aui {

namespace detail {
// A transition samples the clock once for all retargets in the same update.
struct TransitionTimeline {
    virtual ~TransitionTimeline() = default;
    [[nodiscard]] virtual AAnimationClock::Time now() const = 0;
    virtual void started() = 0;
    virtual void stopped() = 0;
};

template <class T>
concept SpringValue = std::floating_point<T> || std::signed_integral<T> || std::same_as<T, AMetric>;

template <SpringValue T>
double springValue(T value, T destination) {
    if constexpr (std::same_as<T, AMetric>) {
        return AMetric::fromPxToMetric(value.getValuePx(), destination.getUnit());
    } else {
        return value;
    }
}

template <SpringValue T>
T fromSpringValue(double value, T destination) {
    if constexpr (std::same_as<T, AMetric>) {
        return AMetric(float(value), destination.getUnit());
    } else if constexpr (std::integral<T>) {
        if (value >= double(std::numeric_limits<T>::max())) {
            return std::numeric_limits<T>::max();
        }
        if (value <= double(std::numeric_limits<T>::lowest())) {
            return std::numeric_limits<T>::lowest();
        }
        return T(std::round(value));
    } else {
        return T(value);
    }
}

template <class T>
T interpolate(const T& from, const T& to, float t) {
    if constexpr (std::integral<T>) {
        return static_cast<T>(std::round(std::lerp(double(from), double(to), t)));
    } else if constexpr (std::floating_point<T>) {
        return std::lerp(from, to, T(t));
    } else {
        return from * (1.f - t) + to * t;
    }
}

inline AMetric interpolate(AMetric from, AMetric to, float t) {
    if (from.getUnit() == to.getUnit()) {
        return AMetric(std::lerp(from.getRawValue(), to.getRawValue(), t), from.getUnit());
    }
    return AMetric(std::lerp(from.getValuePx(), to.getValuePx(), t), AMetric::T_PX);
}
}   // namespace detail

/**
 * @brief An animated value driven by explicit targets on the UI thread.
 * @details
 * Read the value in AUI_REACT or connect to changed(). A new target starts at the displayed value.
 * The animation belongs to this object and continues if the caller drops the returned future.
 */
template <class T>
class Animatable final : public AObject {
    template <class>
    friend class AnimatedState;

public:
    explicit Animatable(T initial, _<AAnimationClock> clock = AAnimationClock::current())
      : mValue(std::move(initial)), mClock(std::move(clock)), mFrom(mValue.raw), mTo(mValue.raw) {
        if (!mClock) {
            throw AException("Animation requires a clock");
        }
    }

    ~Animatable() override { interrupt(); }

    [[nodiscard]] const T& value() const & { return *mValue; }
    [[nodiscard]] T value() const && { return value(); }
    [[nodiscard]] const T& operator*() const & { return value(); }
    [[nodiscard]] T operator*() const && { return value(); }
    [[nodiscard]] const T& targetValue() const & { return mTo; }
    [[nodiscard]] T targetValue() const && { return targetValue(); }
    [[nodiscard]] bool isRunning() const noexcept { return mFrame.value != nullptr; }
    [[nodiscard]] auto& changed() & { return mValue.changed; }
    auto& changed() && = delete; // ====================> Keep the Animatable alive.

    /** Start without allocating a future when no continuation is needed. */
    template <class Spec = Tween>
    void start(T target, Spec spec = {}) {
        begin(target, checked(std::move(spec)), std::nullopt);
    }

    /** Resolves to true at the destination, false on interruption, stop or destruction. */
    template <class Spec = Tween>
    AFuture<bool> animateTo(T target, Spec spec = {}) {
        return animateToAt(mClock->mContinuationTime, std::move(target), std::move(spec));
    }

    /** Use a shared start time for parallel motions. Catch up immediately if a frame crossed a phase boundary. */
    template <class Spec = Tween>
    AFuture<bool> animateToAt(AOptional<AAnimationClock::Time> startTime, T target, Spec spec = {}) {
        auto options = checked(std::move(spec));
        return AFuture<bool>::create([&](AFuture<bool>::Resolver resolver) {
            begin(target, std::move(options), std::move(resolver), startTime);
        });
    }

    /** Stop at the displayed value. */
    void stop() { interrupt(); }

    /** Interrupt the current animation and publish the new value immediately. */
    void snapTo(T value) { interrupt(std::move(value)); }

private:
    struct Motion {
        Spring spring;
        double initialVelocity = 0;
        double velocity = 0;
    };

    using Completion = AOptional<AFuture<bool>::Resolver>;
    Completion mCompletion;
    AProperty<T> mValue;
    std::variant<Tween, Motion> mSpec;
    _<AAnimationClock> mClock;
    _<detail::TransitionTimeline> mGroup;
    AAbstractSignal::AutoDestroyedConnection mFrame;
    AAnimationClock::Time mStart {};
    T mFrom;
    T mTo;
    emits<T> mFinished;

    static Tween checked(Tween tween) {
        if (tween.duration.count() < 0 || tween.delay.count() < 0 || !tween.easing || tween.iterations == 0) {
            throw AException("Invalid tween parameters");
        }
        return tween;
    }

    static Motion checked(Spring spring) requires detail::SpringValue<T> {
        for (float parameter : { spring.stiffness, spring.dampingRatio, spring.visibilityThreshold }) {
            if (!(parameter > 0) || !std::isfinite(parameter)) {
                throw AException("Spring parameters must be finite and positive");
            }
        }
        return { spring };
    }

    void begin(const T& target, std::variant<Tween, Motion> spec, Completion completion,
               AOptional<AAnimationClock::Time> startTime = std::nullopt) {
        if (auto* next = std::get_if<Motion>(&spec)) {
            if (auto* current = std::get_if<Motion>(&mSpec)) {
                next->velocity = current->velocity;
            }
        }
        auto interrupted = std::exchange(mCompletion, std::move(completion));
        mSpec = std::move(spec);
        retarget(target, startTime);
        AUI_NULLSAFE(interrupted)->supplyValue(false);
    }

    void interrupt(AOptional<T> value = std::nullopt) {
        auto interrupted = std::exchange(mCompletion, std::nullopt);
        if (auto* motion = std::get_if<Motion>(&mSpec)) {
            motion->velocity = 0;
        }
        if (isRunning()) {
            mClock->unsubscribe(mFrame);
            AUI_NULLSAFE(mGroup)->stopped();
        }
        if (value) {
            mTo = *value;
            mValue = std::move(*value);
        } else {
            mTo = mValue.raw;
        }
        AUI_NULLSAFE(interrupted)->supplyValue(false);
    }

    void retarget(const T& next, AOptional<AAnimationClock::Time> startTime = std::nullopt) {
        mFrom = mValue.raw;
        const auto now = mGroup ? mGroup->now() : mClock->now();
        mStart = startTime.valueOr(now);
        if (auto* motion = std::get_if<Motion>(&mSpec)) {
            if constexpr (std::same_as<T, AMetric>) {
                auto speed = AMetric(float(motion->velocity), mTo.getUnit());
                motion->velocity = detail::springValue(speed, next);
            }
            motion->initialVelocity = motion->velocity;
            mTo = next;
            if (mFrom == mTo && motion->velocity == 0.) {
                finish(mTo);
                return;
            }
        } else {
            const auto& tween = std::get<Tween>(mSpec);
            mTo = next;
            if (mFrom == mTo || (tween.duration.count() == 0 && tween.delay.count() == 0)) {
                finish(mTo);
                return;
            }
            mStart += tween.delay;
        }
        if (!mFrame.value) {
            mFrame = mClock->subscribe(this, [this](AAnimationClock::Time time) { advance(time); });
            AUI_NULLSAFE(mGroup)->started();
        }
        if (mStart < now) {
            advance(now);
        }
    }

    void advance(AAnimationClock::Time time) {
        if (time < mStart) {
            return;
        }
        const auto elapsed = time - mStart;
        if constexpr (detail::SpringValue<T>) {
            if (auto* motion = std::get_if<Motion>(&mSpec)) {
                const double destination = detail::springValue(mTo, mTo);
                const auto sample = detail::sampleSpring(
                    motion->spring, detail::springValue(mFrom, mTo) - destination, motion->initialVelocity,
                    std::chrono::duration<double>(elapsed).count());
                const double threshold = motion->spring.visibilityThreshold;
                if (std::abs(sample.displacement) <= threshold &&
                    std::abs(sample.velocity) <= threshold * std::sqrt(motion->spring.stiffness)) {
                    motion->velocity = 0;
                    finish(mTo);
                } else {
                    motion->velocity = sample.velocity;
                    mValue = detail::fromSpringValue(destination + sample.displacement, mTo);
                }
                return;
            }
        }
        const auto& tween = std::get<Tween>(mSpec);
        const bool reverse = tween.repeatMode == RepeatMode::REVERSE;
        if (tween.duration.count() == 0 ||
            (tween.iterations != Tween::FOREVER && elapsed / tween.duration >= tween.iterations)) {
            finish(reverse && tween.iterations % 2 == 0 ? mFrom : mTo, mStart + tween.duration * tween.iterations);
            return;
        }
        const auto iteration = elapsed / tween.duration;
        float t = std::chrono::duration<float, std::milli>(elapsed % tween.duration).count() / tween.duration.count();
        if (reverse && iteration % 2 == 1) {
            t = 1.f - t;
        }
        mValue = detail::interpolate(mFrom, mTo, tween.easing(t));
    }

    void finish(T result, AOptional<AAnimationClock::Time> end = std::nullopt) {
        auto clock = mClock;
        auto completed = std::exchange(mCompletion, std::nullopt);
        const bool wasRunning = isRunning();
        mClock->unsubscribe(mFrame);
        mValue = result;
        if (wasRunning && mGroup) {
            mGroup->stopped();
        }
        emit mFinished(result);
        if (completed) {
            auto previous = std::exchange(clock->mContinuationTime, end);
            completed->supplyValue(true);
            clock->mContinuationTime = previous;
        }
    }
};
}   // namespace aui
