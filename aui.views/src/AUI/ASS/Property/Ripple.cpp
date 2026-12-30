// SPDX-License-Identifier: MPL-2.0
#include "Ripple.h"

#include <AUI/Render/RenderHints.h>
#include <AUI/View/AView.h>
#include <AUI/Util/Declarative/AInteractionSource.h>

namespace aui {
RippleState::RippleState(std::chrono::milliseconds duration, _<AAnimationClock> clock)
    : mClock(std::move(clock)), mDuration(duration) {
    if (!mClock || mDuration.count() <= 0) {
        throw AException("A ripple requires a clock and a positive duration");
    }
}

RippleState::~RippleState() { mClock->unsubscribe(mFrame); }

void RippleState::trigger(AOptional<glm::vec2> position) {
    mOrigin = position;
    mProgress = 0.f;
    mStart = mClock->now();
    if (!isRunning()) {
        mFrame = mClock->subscribe(this, [this](AAnimationClock::Time time) {
            if (time >= mStart + mDuration) {
                cancel();
                return;
            }
            if (time >= mStart) {
                mProgress = std::chrono::duration<float, std::milli>(time - mStart).count() / mDuration.count();
                emit mRedraw;
            }
        });
    }
    emit mRedraw;
}

void RippleState::cancel() {
    if (!isRunning()) {
        return;
    }
    mClock->unsubscribe(mFrame);
    mProgress = 0.f;
    emit mRedraw;
}
}   // namespace aui

namespace ass {
class RippleIndication final : public aui::Indication {
public:
    RippleIndication(AView& view, Ripple ripple) : mView(view), mRipple(std::move(ripple)) {
        if (mRipple.state) {
            connectRedraw();
        }
    }

    void onInteraction(const aui::Interaction& event) override {
        if (event.type == aui::Interaction::PRESS) {
            if (!mRipple.state) {
                mRipple.state = _new<aui::RippleState>();
                connectRedraw();
            }
            mPointer = event.pointerIndex;
            mRipple.state->trigger(event.position);
        } else if (event.type == aui::Interaction::CANCEL && mPointer == event.pointerIndex && mRipple.state) {
            mRipple.state->cancel();
        }
    }

    void draw(IRenderer& render, glm::vec2 size) const override { mRipple.draw(render, size); }

    bool update(const Ripple& ripple) {
        if (mExternal != bool(ripple.state) || (mExternal && mRipple.state != ripple.state)) {
            return false;
        }
        mRipple.color = ripple.color;
        mRipple.radius = ripple.radius;
        return true;
    }

private:
    AView& mView;
    Ripple mRipple;
    bool mExternal = bool(mRipple.state);
    APointerIndex mPointer;
    AAbstractSignal::AutoDestroyedConnection mRedraw;

    void connectRedraw() {
        mRedraw = AObject::connect(mRipple.state->mRedraw, &mView, &AView::redraw);
    }
};

Modifier operator|(Modifier modifier, Ripple ripple) {
    modifier.indication([ripple = std::move(ripple)](AView& view, std::unique_ptr<aui::Indication> previous)
                            -> std::unique_ptr<aui::Indication> {
        if (auto effect = dynamic_cast<RippleIndication*>(previous.get()); effect && effect->update(ripple)) {
            return previous;
        }
        return std::make_unique<RippleIndication>(view, ripple);
    });
    return modifier;
}

void Ripple::draw(IRenderer& render, glm::vec2 size) const {
    if (!state || !state->isRunning() || state->progress() <= 0.f || size.x <= 0.f || size.y <= 0.f) {
        return;
    }
    const auto center = state->origin().valueOr(size * 0.5f);
    const auto distance = glm::length(glm::max(center, size - center));
    const float remaining = 1.f - state->progress();
    const float extent = distance * (1.f - remaining * remaining);
    auto fill = color;
    fill.a *= remaining;
    const float corner = glm::clamp(radius->getValuePx(), 0.f, 0.5f * glm::min(size.x, size.y));
    RenderHints::PushMask mask(render, [&] {
        ASolidBrush brush { AColor::WHITE };
        if (corner > 0) {
            render.roundedRectangle(brush, {}, size, corner);
        } else {
            render.rectangle(brush, {}, size);
        }
    });
    render.roundedRectangle(ASolidBrush { fill }, center - extent, glm::vec2(2.f * extent), extent);
}
}   // namespace ass
