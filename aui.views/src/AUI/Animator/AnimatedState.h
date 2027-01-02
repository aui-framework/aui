// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/Animatable.h>
#include <AUI/Common/APropertyPrecomputed.h>

namespace aui {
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
      : AnimatedState(std::move(target), std::move(spec), std::move(clock), nullptr) {}

    [[nodiscard]] const T& value() const & { return mAnimation->value(); }
    [[nodiscard]] T value() const && { return value(); }
    [[nodiscard]] const T& operator*() const & { return value(); }
    [[nodiscard]] T operator*() const && { return value(); }
    [[nodiscard]] bool isRunning() const { return mAnimation->isRunning(); }
    [[nodiscard]] const T& targetValue() const & { return mAnimation->targetValue(); }
    [[nodiscard]] T targetValue() const && { return targetValue(); }
    [[nodiscard]] auto& finished() const & { return mAnimation->mFinished; }
    auto& finished() const && = delete; // ====================> Keep the AnimatedState alive.

private:
    template <class>
    friend class Transition;

    template <class F, class Spec>
    AnimatedState(react::Expression<F> target, Spec spec, _<AAnimationClock> clock, _<detail::TransitionTimeline> group)
      : mTarget(_new<APropertyPrecomputed<T>>(std::move(target))),
        mAnimation(_new<Animatable<T>>(**mTarget, std::move(clock))) {
        mAnimation->mGroup = std::move(group);
        if constexpr (std::invocable<const Spec&>) {
            AObject::connect(mTarget->changed, mAnimation, [&animation = *mAnimation, spec = std::move(spec)](const T& next) {
                if (animation.targetValue() != next) {
                    animation.start(next, spec());
                }
            });
        } else {
            mAnimation->mSpec = Animatable<T>::checked(std::move(spec));
            AObject::connect(mTarget->changed, mAnimation, [&animation = *mAnimation](const T& next) {
                if (animation.targetValue() != next) {
                    animation.retarget(next);
                }
            });
        }
    }

    _<APropertyPrecomputed<T>> mTarget;
    _<Animatable<T>> mAnimation;
};

/**
 * @brief Animate a reactive destination. Later changes start at the last displayed value.
 * @param spec A fixed animation spec or a function that selects one each time the destination changes.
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
