// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/AnimatedState.h>
#include <AUI/Common/AOptional.h>
#include <AUI/Util/kAUI.h>

namespace aui {
/**
 * @brief A shared destination for several animations.
 * @details
 * The target is evaluated once per change. Each property maps the target to its own destination and
 * keeps its own timing. The last active property determines when the transition settles.
 */
template <class T>
class Transition {
public:
    template <class F>
    explicit Transition(react::Expression<F> target, _<AAnimationClock> clock = AAnimationClock::current())
      : mGroup(_new<Group>(std::move(target), std::move(clock))) {}

    /** Project the target state onto an animated value. Keep the returned handle for as long as it is needed. */
    template <class Project, class Spec = Tween>
        requires std::invocable<const Project&, const T&>
    [[nodiscard]] auto animate(Project project, Spec spec = {}) const {
        using Value = std::remove_cvref_t<std::invoke_result_t<const Project&, const T&>>;
        auto target = react::makeExpression([group = mGroup, project = std::move(project)] {
            return std::invoke(project, *group->destination);
        });
        if constexpr (std::invocable<const Spec&, const T&, const T&>) {
            auto timing = [group = mGroup, spec = std::move(spec)] {
                return std::invoke(spec, group->current.raw, group->destination.raw);
            };
            return AnimatedState<Value>(std::move(target), std::move(timing), mGroup->clock, mGroup);
        } else {
            return AnimatedState<Value>(std::move(target), std::move(spec), mGroup->clock, mGroup);
        }
    }

    /** The last state reached by all live properties. */
    [[nodiscard]] const T& currentState() const { return *mGroup->current; }
    [[nodiscard]] const T& targetState() const { return *mGroup->destination; }
    [[nodiscard]] bool isRunning() const { return *mGroup->running; }

private:
    struct Group final : AObject, detail::TransitionTimeline {
        _<AAnimationClock> clock;
        APropertyPrecomputed<T> source;
        AProperty<T> destination;
        AProperty<T> current;
        AProperty<bool> running = false;
        AOptional<AAnimationClock::Time> start;
        std::size_t active = 0;

        template <class F>
        Group(react::Expression<F> target, _<AAnimationClock> timeline)
          : clock(std::move(timeline)), source(std::move(target)), destination(*source), current(destination.raw) {
            if (!clock) {
                throw AException("Transition requires a clock");
            }
            connect(source.changed, [this](const T& next) {
                start = clock->now();
                AUI_DEFER {
                    start.reset();
                    synchronize();
                };
                destination = next;
            });
        }

        [[nodiscard]] AAnimationClock::Time now() const override {
            return start ? *start : clock->now();
        }

        void started() override {
            ++active;
            if (!start) {
                synchronize();
            }
        }

        void stopped() override {
            --active;
            if (!start) {
                synchronize();
            }
        }

        void synchronize() {
            if (active == 0) {
                current = destination.raw;
            }
            running = active != 0;
        }
    };

    _<Group> mGroup;
};

/** Construct once when building a component. Later changes to the expression retarget all live properties. */
template <class F>
[[nodiscard]] auto updateTransition(
    react::Expression<F> target, _<AAnimationClock> clock = AAnimationClock::current()) {
    using T = std::remove_cvref_t<std::invoke_result_t<F>>;
    return Transition<T>(std::move(target), std::move(clock));
}
}   // namespace aui
