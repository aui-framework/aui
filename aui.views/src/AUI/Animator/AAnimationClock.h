// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Common/AProperty.h>
#include <AUI/Common/ATimer.h>
#include <chrono>

namespace aui {
template <class T>
class Animatable;
class RippleState;
}

/**
 * @brief Shared UI-thread timeline for animations created by aui::animateAsState.
 * @details
 * The clock runs while there are active transitions. Pause it before changing the target to sample exact frames.
 * A separate clock can be supplied to a group of animations or to a test.
 */
class API_AUI_VIEWS AAnimationClock final : public AObject {
    template <class T>
    friend class aui::Animatable;
    friend class aui::RippleState;

public:
    using Time = std::chrono::nanoseconds;

    AAnimationClock();

    [[nodiscard]] static _<AAnimationClock> current();
    [[nodiscard]] Time now() const;
    [[nodiscard]] bool paused() const { return *mPaused; }
    [[nodiscard]] float scale() const { return *mScale; }
    [[nodiscard]] bool hasAnimations() const { return mActive != 0; }

    void setPaused(bool paused);
    void setScale(float scale);

    /** Pause and advance by an exact amount of animation time, independent of the playback scale. */
    void step(Time delta);

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point mOrigin = Clock::now();
    // Carry unused frame time into the next tween when a sequence resumes inline.
    AOptional<Time> mContinuationTime;
    Time mElapsed {};
    AProperty<bool> mPaused = false;
    AProperty<float> mScale = 1.f;
    _<ATimer> mTimer;
    emits<Time> mFrame;
    std::size_t mActive = 0;

    using Subscription = AAbstractSignal::AutoDestroyedConnection;

    template <class Fn>
    [[nodiscard]] Subscription subscribe(AObject* receiver, Fn&& fn) {
        Subscription subscription { connect(mFrame, receiver, std::forward<Fn>(fn)) };
        ++mActive;
        updateTimer();
        return subscription;
    }

    void unsubscribe(Subscription& subscription);
    void updateTimer();
};
