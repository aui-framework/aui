// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/AAnimationClock.h>
#include <AUI/Animator/AnimationSpec.h>
#include <AUI/Animator/Curves/linear.h>
#include <AUI/Common/APropertyPrecomputed.h>
#include <AUI/Util/AMetric.h>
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
 * @brief A copyable handle to an animated, read-only property. Read it with *state inside AUI_REACT.
 * @details
 * Copies share the same animation, its target expression and frame subscription. Dropping the last handle
 * disconnects both subscriptions, even mid-animation.
 */
template <class T>
class AnimatedState {
public:
    template <class F, class Spec>
    AnimatedState(react::Expression<F> target, Spec spec, _<AAnimationClock> clock)
      : mState(_new<State>(std::move(target), std::move(spec), std::move(clock))) {}

    [[nodiscard]] const T& value() const { return *mState->value; }
    [[nodiscard]] const T& operator*() const { return value(); }
    [[nodiscard]] bool isRunning() const { return mState->frame.value != nullptr; }
    [[nodiscard]] const T& targetValue() const { return mState->to; }
    [[nodiscard]] auto& finished() const { return mState->finished; }

private:
    template <class>
    friend class Transition;

    template <class F, class Spec>
    AnimatedState(react::Expression<F> target, Spec spec, _<AAnimationClock> clock, _<detail::TransitionTimeline> group)
      : mState(_new<State>(std::move(target), std::move(spec), std::move(clock), std::move(group))) {}

    struct Motion {
        Spring spring;
        double initialVelocity = 0;
        double velocity = 0;
    };

    struct State final : AObject {
        APropertyPrecomputed<T> target;
        AProperty<T> value;
        std::variant<Tween, Motion> spec;
        _<AAnimationClock> clock;
        _<detail::TransitionTimeline> group;
        AAbstractSignal::AutoDestroyedConnection frame;
        AAnimationClock::Time start {};
        T from;
        T to;
        emits<T> finished;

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

        template <class F, class Spec>
        State(react::Expression<F> expression, Spec options, _<AAnimationClock> timeline,
              _<detail::TransitionTimeline> transition = nullptr)
          : target(std::move(expression)), value(*target), spec(checked(std::move(options))), clock(std::move(timeline)),
            group(std::move(transition)), from(value.raw), to(value.raw) {
            if (!clock) {
                throw AException("Animation requires a clock");
            }
            connect(target.changed, [this](const T& next) { retarget(next); });
        }

        ~State() override {
            if (frame.value) {
                clock->unsubscribe(frame);
                AUI_NULLSAFE(group)->stopped();
            }
        }

        void retarget(const T& next) {
            if (to == next) {
                return;
            }
            from = value.raw;
            start = group ? group->now() : clock->now();
            if (auto* motion = std::get_if<Motion>(&spec)) {
                if constexpr (std::same_as<T, AMetric>) {
                    auto speed = AMetric(float(motion->velocity), to.getUnit());
                    motion->velocity = detail::springValue(speed, next);
                }
                motion->initialVelocity = motion->velocity;
                to = next;
                if (from == to && motion->velocity == 0.) {
                    finish(to);
                    return;
                }
            } else {
                const auto& tween = std::get<Tween>(spec);
                to = next;
                if (from == to || (tween.duration.count() == 0 && tween.delay.count() == 0)) {
                    finish(to);
                    return;
                }
                start += tween.delay;
            }
            if (!frame.value) {
                frame = clock->subscribe(this, [this](AAnimationClock::Time time) { advance(time); });
                AUI_NULLSAFE(group)->started();
            }
        }

        void advance(AAnimationClock::Time time) {
            if (time < start) {
                return;
            }
            const auto elapsed = time - start;
            if constexpr (detail::SpringValue<T>) {
                if (auto* motion = std::get_if<Motion>(&spec)) {
                    const double destination = detail::springValue(to, to);
                    const auto sample = detail::sampleSpring(
                        motion->spring, detail::springValue(from, to) - destination, motion->initialVelocity,
                        std::chrono::duration<double>(elapsed).count());
                    const double threshold = motion->spring.visibilityThreshold;
                    if (std::abs(sample.displacement) <= threshold &&
                        std::abs(sample.velocity) <= threshold * std::sqrt(motion->spring.stiffness)) {
                        motion->velocity = 0;
                        finish(to);
                    } else {
                        motion->velocity = sample.velocity;
                        value = detail::fromSpringValue(destination + sample.displacement, to);
                    }
                    return;
                }
            }
            const auto& tween = std::get<Tween>(spec);
            const bool reverse = tween.repeatMode == RepeatMode::REVERSE;
            if (tween.duration.count() == 0 ||
                (tween.iterations != Tween::FOREVER && elapsed / tween.duration >= tween.iterations)) {
                finish(reverse && tween.iterations % 2 == 0 ? from : to);
                return;
            }
            const auto iteration = elapsed / tween.duration;
            float t = std::chrono::duration<float, std::milli>(elapsed % tween.duration).count() / tween.duration.count();
            if (reverse && iteration % 2 == 1) {
                t = 1.f - t;
            }
            value = detail::interpolate(from, to, tween.easing(t));
        }

        void finish(T result) {
            const bool wasRunning = frame.value != nullptr;
            clock->unsubscribe(frame);
            value = result;
            if (wasRunning && group) {
                group->stopped();
            }
            emit finished(result);
        }
    };

    _<State> mState;
};

/**
 * @brief Animate a reactive destination. Later changes start at the last displayed value.
 * @details
 * <!-- aui:snippet examples/ui/animated_buttons/src/main.cpp animatedButton -->
 */
template <class F, class Spec = Tween>
[[nodiscard]] auto animateAsState(
    react::Expression<F> target, Spec spec = {}, _<AAnimationClock> clock = AAnimationClock::current()) {
    using T = std::remove_cvref_t<std::invoke_result_t<F>>;
    return AnimatedState<T>(std::move(target), std::move(spec), std::move(clock));
}
}   // namespace aui
