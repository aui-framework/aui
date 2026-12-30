// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/AAnimationClock.h>
#include <AUI/Common/AColor.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Util/Declarative/Contracts.h>
#include <AUI/Util/Declarative/Modifier.h>

namespace ass {
struct Ripple;
class RippleIndication;
}

namespace aui {
/**
 * @brief An optional controller for a ripple. Trigger it from another event or share it between surfaces.
 * @details
 * The position is relative to the view, in pixels. Without a position the wave starts at the center.
 * Triggering again replaces the previous wave.
 */
class API_AUI_VIEWS RippleState final : public AObject {
    friend class ass::RippleIndication;
    friend struct ass::Ripple;

public:
    explicit RippleState(
        std::chrono::milliseconds duration = std::chrono::milliseconds(320),
        _<AAnimationClock> clock = AAnimationClock::current());
    ~RippleState() override;

    void trigger(AOptional<glm::vec2> position = std::nullopt);
    void cancel();
    [[nodiscard]] bool isRunning() const noexcept { return mFrame.value != nullptr; }
    [[nodiscard]] float progress() const noexcept { return mProgress; }
    [[nodiscard]] AOptional<glm::vec2> origin() const noexcept { return mOrigin; }

private:
    _<AAnimationClock> mClock;
    AAbstractSignal::AutoDestroyedConnection mFrame;
    AAnimationClock::Time mStart {};
    std::chrono::milliseconds mDuration;
    AOptional<glm::vec2> mOrigin;
    float mProgress = 0.f;
    emits<> mRedraw;
};
}   // namespace aui

namespace ass {
/**
 * @brief Paint a wave at the contact point of a mouse press or touch, clipped to the component.
 * @details
 * A private state is allocated on first press. Supply a state to trigger a ripple programmatically.
 * Only the last ripple in a modifier chain applies. The radius is the corner radius of the clipping mask.
 */
struct Ripple {
    AColor color = AColor(1.f, 1.f, 1.f, 0.30f);
    aui::contract::In<AMetric> radius = 0_dp;
    _<aui::RippleState> state;

    void draw(IRenderer& render, glm::vec2 size) const;
};

API_AUI_VIEWS Modifier operator|(Modifier modifier, Ripple ripple);
}   // namespace ass
