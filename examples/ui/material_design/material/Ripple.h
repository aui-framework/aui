// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/AAnimationClock.h>
#include <AUI/Common/AColor.h>
#include <AUI/Common/AProperty.h>
#include <AUI/Thread/AFuture.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Util/Declarative/Contracts.h>
#include <AUI/Util/Declarative/Modifier.h>
#include <AUI/Util/Declarative/AInteractionSource.h>

class AAsyncHolder;

namespace material {
class RippleState;

/**
 * @brief Paint a wave at the contact point of a mouse press or touch, clipped to the component.
 * @details
 * A private state is allocated on first press. Supply a state to trigger a ripple programmatically.
 * Only the last ripple in a modifier chain applies. The radius is the corner radius of the clipping mask.
 */
struct Ripple {
    enum class Origin {
        CONTACT,
        PARENT_CONTACT,
        CENTER,
    };

    aui::contract::In<AColor> color = AColor(1.f, 1.f, 1.f, 0.30f);
    aui::contract::In<AMetric> radius = 0_dp;
    _<RippleState> state;
    /** Observe another touch target instead of local presses. */
    _<AInteractionSource> interactionSource;
    /** Use PARENT_CONTACT when the source reports coordinates relative to the immediate parent. */
    Origin origin = Origin::CONTACT;
};

ass::Modifier operator|(ass::Modifier modifier, Ripple ripple);

class RippleAnimation;

/**
 * @brief An optional controller for a ripple. Trigger it from another event or share it between surfaces.
 * @details
 * The position is relative to the view, in pixels. Without a position the wave starts at the center.
 * A new press lets the previous wave fade out. A programmatic trigger replaces it.
 */
class RippleState final : public AObject {
    friend class RippleIndication;

public:
    explicit RippleState(
        std::chrono::milliseconds duration = std::chrono::milliseconds(375),
        _<AAnimationClock> clock = AAnimationClock::current());

    void trigger(AOptional<glm::vec2> position = std::nullopt);
    /** Forward a press, release or cancellation from a separate touch target. */
    void onInteraction(const aui::Interaction& event, AOptional<glm::vec2> localOrigin);
    void cancel();
    [[nodiscard]] bool isRunning() const noexcept { return !mWaves->value().empty(); }
    [[nodiscard]] float progress() const noexcept;
    [[nodiscard]] AOptional<glm::vec2> origin() const noexcept { return mOrigin; }

private:
    using Waves = AProperty<AVector<_<RippleAnimation>>>;

    _<AAnimationClock> mClock;
    std::chrono::milliseconds mDuration;
    _<Waves> mWaves = _new<Waves>();
    AOptional<APointerIndex> mPointer;
    AOptional<glm::vec2> mOrigin;
    _<AAsyncHolder> mAnimations;

    static AFuture<> playWave(_<Waves> waves, _<RippleAnimation> wave);
    void endPress();
};
}   // namespace material
