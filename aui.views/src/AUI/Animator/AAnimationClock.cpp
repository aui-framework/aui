// SPDX-License-Identifier: MPL-2.0
#include "AAnimationClock.h"
#include <cmath>

using namespace std::chrono_literals;

AAnimationClock::AAnimationClock() : mTimer(_new<ATimer>(16ms)) {
    setSlotsCallsOnlyOnMyThread(true);
    connect(mTimer->fired, [this] {
        if (!mPaused.raw) {
            emit mFrame(now());
            updateTimer();
        }
    });
}

_<AAnimationClock> AAnimationClock::current() {
    static thread_local auto clock = _new<AAnimationClock>();
    return clock;
}

AAnimationClock::Time AAnimationClock::now() const {
    if (mPaused.raw) {
        return mElapsed;
    }
    const auto elapsed = (Clock::now() - mOrigin) * double(mScale.raw);
    return mElapsed + std::chrono::duration_cast<Time>(elapsed);
}

void AAnimationClock::setPaused(bool paused) {
    if (paused == mPaused.raw) {
        return;
    }
    mElapsed = now();
    mOrigin = Clock::now();
    mPaused = paused;
    updateTimer();
}

void AAnimationClock::setScale(float scale) {
    if (!(scale > 0) || !std::isfinite(scale)) {
        throw AException("Animation scale must be finite and positive");
    }
    mElapsed = now();
    mOrigin = Clock::now();
    mScale = scale;
}

void AAnimationClock::step(Time delta) {
    if (delta < Time::zero()) {
        throw AException("Animation step must be nonnegative");
    }
    setPaused(true);
    mElapsed += delta;
    emit mFrame(mElapsed);
    updateTimer();
}

void AAnimationClock::unsubscribe(Subscription& subscription) {
    if (!subscription.value) {
        return;
    }
    subscription = nullptr;
    --mActive;
    updateTimer();
}

void AAnimationClock::updateTimer() {
    mTimer->setRunning(!mPaused.raw && hasAnimations());
    // Connections removed from inside their own callback are normally collected on the next signal emission.
    if (!hasAnimations() && !mFrame.isAtSignalEmissionState()) {
        mFrame.clearAllOutgoingConnections();
    }
}
