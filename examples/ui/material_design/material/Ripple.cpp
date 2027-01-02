// SPDX-License-Identifier: MPL-2.0
#include "Ripple.h"

#include <AUI/Animator/Animatable.h>
#include <AUI/Render/RenderHints.h>
#include <AUI/Thread/AAsyncHolder.h>
#include <AUI/Thread/ACompletableDeferred.h>
#include <AUI/Util/kAUI.h>
#include <AUI/View/AView.h>

// Only this implementation borrows its receiver. RippleState holds each wave until its job ends.
template <>
struct std::coroutine_traits<AFuture<>, material::RippleAnimation&> : std::coroutine_traits<AFuture<>> {};

namespace material {
using aui::Animatable;
using aui::Interaction;
using aui::Tween;
namespace animation_curves = aui::animation_curves;

class RippleAnimation final {
public:
    /// [waveSequence]
    AFuture<> animate() & {
        co_await fadeIn();
        mFinishedFadingIn = true;
        co_await mPointerReleased;
        co_await fadeOut();
    }
    /// [waveSequence]

private:
    /// [waveMotion]
    AFuture<> fadeIn() & {
        co_await AFuture<>::all(
            mAlpha.animateTo(1.f, Tween { .duration = mExpansion / 3, .easing = animation_curves::Linear {} }),
            mRadius.animateTo(1.f, Tween { .duration = mExpansion }),
            mCenter.animateTo(1.f, Tween { .duration = mExpansion, .easing = animation_curves::Linear {} }));
    }

    AFuture<> fadeOut() & {
        co_await mAlpha.animateTo(0.f, Tween { .duration = mFadeOut, .easing = animation_curves::Linear {} });
    }
    /// [waveMotion]

public:
    void onPointerReleased() {
        // Make a quick tap visible even if it ended before the first frame.
        if (!mFinishedFadingIn) {
            mAlpha.snapTo(1.f);
        }
        mPointerReleased.complete();
    }

    [[nodiscard]] float progress() const {
        const float expansion = float(mExpansion.count()) / float((mExpansion + mFadeOut).count());
        const float fade = 1.f - *mAlpha;
        return *mCenter * expansion + (mFinishedFadingIn ? fade * (1.f - expansion) : 0.f);
    }

    void draw(IRenderer& render, glm::vec2 size, AColor color) const {
        const auto middle = size * 0.5f;
        const float start = glm::max(size.x, size.y) * 0.3f;
        const float end = glm::length(middle) + (10_dp).getValuePx();
        const auto position = glm::mix(mOrigin.valueOr(middle), middle, *mCenter);
        const float extent = std::lerp(start, end, *mRadius);
        color.a *= *mAlpha;
        if (color.a > 0.f) {
            render.roundedRectangle(ASolidBrush { color }, position - extent, glm::vec2(2.f * extent), extent);
        }
    }

    using Duration = std::chrono::milliseconds;

    RippleAnimation(Duration duration, const _<AAnimationClock>& clock, AOptional<glm::vec2> origin)
        : mOrigin(origin), mAlpha(0.f, clock), mRadius(0.f, clock), mCenter(0.f, clock),
          mExpansion(duration * 3 / 5), mFadeOut(duration - mExpansion) {}

private:
    AOptional<glm::vec2> mOrigin;
    Animatable<float> mAlpha;
    Animatable<float> mRadius;
    Animatable<float> mCenter;
    Duration mExpansion;
    Duration mFadeOut;
    bool mFinishedFadingIn = false;
    ACompletableDeferred<> mPointerReleased;
};

RippleState::RippleState(std::chrono::milliseconds duration, _<AAnimationClock> clock)
    : mClock(std::move(clock)), mDuration(duration) {
    if (!mClock || duration.count() <= 0) {
        throw AException("A ripple requires a clock and a positive duration");
    }
}

/// [playWave]
AFuture<> RippleState::playWave(_<Waves> waves, _<RippleAnimation> wave) {
    waves->writeScope()->push_back(wave);
    AUI_DEFER { waves->writeScope()->removeFirst(wave); };
    co_await wave->animate();
}
/// [playWave]

void RippleState::trigger(AOptional<glm::vec2> position) {
    const auto keepAlive = weak_from_this().lock();
    cancel();
    onInteraction({ .type = Interaction::PRESS }, position);
    endPress();
}

void RippleState::onInteraction(const Interaction& event, AOptional<glm::vec2> localOrigin) {
    if (event.type == Interaction::PRESS) {
        const auto keepAlive = weak_from_this().lock();
        endPress();
        mPointer = event.pointerIndex;
        mOrigin = localOrigin;
        if (!mAnimations) {
            mAnimations = _new<AAsyncHolder>(aui::Resume::IMMEDIATE);
        }
        // Publishing the new wave can synchronously cancel the controller.
        const auto animations = mAnimations;
        *animations << playWave(mWaves, _new<RippleAnimation>(mDuration, mClock, localOrigin));
        return;
    }
    const bool released = event.type == Interaction::RELEASE || event.type == Interaction::CANCEL;
    if (released && mPointer && *mPointer == event.pointerIndex) {
        endPress();
    }
}

void RippleState::endPress() {
    if (!mPointer) {
        return;
    }
    mPointer.reset();
    // A quick tap publishes opacity synchronously. An observer can cancel the whole ripple.
    const auto wave = mWaves->value().back();
    wave->onPointerReleased();
}

float RippleState::progress() const noexcept {
    const auto& waves = mWaves->value();
    return waves.empty() ? 0.f : waves.back()->progress();
}

void RippleState::cancel() {
    mPointer.reset();
    mAnimations.reset();
}

class RippleIndication final : public aui::Indication {
public:
    RippleIndication(AView& view, Ripple ripple) : mView(view), mRipple(std::move(ripple)) {}

    ~RippleIndication() override {
        // A shared controller can outlive the surface that would have forwarded the release.
        if (mRipple.state && mRipple.interactionSource && mRipple.interactionSource->pressed()) {
            mRipple.state->endPress();
        }
    }

    _<AInteractionSource> interactionSource() const override { return mRipple.interactionSource; }

    void onInteraction(const Interaction& event) override {
        if (event.type == Interaction::PRESS && !mState) {
            mState = _new<RippleState>();
            mView.redraw();
        }
        if (mState) {
            mState->onInteraction(event, localOrigin(event.position));
        }
    }

    void draw(IRenderer& render, glm::vec2 size) const override;

    bool update(const Ripple& ripple) {
        if (mRipple.state != ripple.state || mRipple.interactionSource != ripple.interactionSource) {
            return false;
        }
        mRipple = ripple;
        return true;
    }

private:
    AView& mView;
    Ripple mRipple;
    _<RippleState> mState = mRipple.state;

    AOptional<glm::vec2> localOrigin(glm::vec2 position) const {
        if (mRipple.origin == Ripple::Origin::CENTER) {
            return std::nullopt;
        }
        if (mRipple.origin == Ripple::Origin::PARENT_CONTACT) {
            position -= glm::vec2(mView.getPosition());
        }
        return position;
    }
};

void RippleIndication::draw(IRenderer& render, glm::vec2 size) const {
    if (!mState || !mState->isRunning() || size.x <= 0.f || size.y <= 0.f) {
        return;
    }
    const float corner = glm::clamp(mRipple.radius->getValuePx(), 0.f, 0.5f * glm::min(size.x, size.y));
    RenderHints::PushMask mask(render, [&] {
        ASolidBrush brush { AColor::WHITE };
        if (corner > 0) {
            render.roundedRectangle(brush, {}, size, corner);
        } else {
            render.rectangle(brush, {}, size);
        }
    });
    for (const auto& wave : mState->mWaves->value()) {
        wave->draw(render, size, *mRipple.color);
    }
}

/// [rippleModifier]
ass::Modifier operator|(ass::Modifier modifier, Ripple ripple) {
    modifier.indication<RippleIndication>(std::move(ripple));
    return modifier;
}
/// [rippleModifier]
}   // namespace material
