// SPDX-License-Identifier: MPL-2.0
#pragma once

/// [scrollAreaKit]
#include "Theme.h"
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Event/APointerPressedEvent.h>
#include <AUI/Event/APointerReleasedEvent.h>
#include <AUI/Render/ARenderContext.h>
#include <AUI/View/AScrollArea.h>

namespace my_org {
namespace detail {
class Scrollbar final : public AView {
public:
    Scrollbar(_<aui::AScrollAreaState> state, ALayoutDirection direction, AColor accent)
        : mState(std::move(state)), mDirection(direction), mAccent(accent) {
        const auto thickness = int(layout::SCROLLBAR);
        setFixedSize(isVertical() ? glm::ivec2 { thickness, 0 } : glm::ivec2 { 0, thickness });
        setExpanding(isVertical() ? glm::ivec2 { 0, 1 } : glm::ivec2 { 1, 0 });
        connect(axis().metrics().changed, this, [this] { redraw(); });
    }

    bool consumesClick(const glm::ivec2&) override { return true; }

    void render(ARenderContext context) override {
        AView::render(context);
        if (axis().metrics()->maximum() == 0) {
            return;
        }
        const auto [start, length] = thumb();
        const auto origin = isVertical() ? glm::vec2 { 0, start } : glm::vec2 { start, 0 };
        const auto size = isVertical() ? glm::vec2 { getWidth(), length } : glm::vec2 { length, getHeight() };
        context.render.roundedRectangle(ASolidBrush { mAccent }, origin, size, layout::SCROLLBAR * 0.5f);
    }

    void onPointerPressed(const APointerPressedEvent& event) override {
        AView::onPointerPressed(event);
        const auto [start, length] = thumb();
        const auto offset = coordinate(event.position) - start;
        mGrabOffset = offset >= 0.f && offset < length ? offset : length * 0.5f;
        moveThumb(coordinate(event.position));
    }

    void onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) override {
        AView::onPointerMove(pos, event);
        if (mGrabOffset) {
            moveThumb(coordinate(pos));
        }
    }

    void onPointerReleased(const APointerReleasedEvent& event) override {
        mGrabOffset.reset();
        AView::onPointerReleased(event);
    }

private:
    struct Thumb {
        float start;
        float length;
    };

    _<aui::AScrollAreaState> mState;
    ALayoutDirection mDirection;
    AColor mAccent;
    AOptional<float> mGrabOffset;

    bool isVertical() const { return mDirection == ALayoutDirection::VERTICAL; }
    float trackLength() const { return isVertical() ? getHeight() : getWidth(); }
    float coordinate(glm::vec2 point) const { return isVertical() ? point.y : point.x; }
    aui::AScrollAxis& axis() const { return isVertical() ? mState->vertical : mState->horizontal; }

    Thumb thumb() const {
        const auto metrics = *axis().metrics();
        const auto extent = trackLength();
        if (metrics.maximum() == 0) {
            return { 0.f, extent };
        }
        const auto minimum = std::min<float>(layout::MIN_THUMB, extent);
        const auto length = std::clamp(extent * metrics.viewportSize / metrics.contentSize, minimum, extent);
        const auto start = (extent - length) * metrics.position / metrics.maximum();
        return { start, length };
    }

    void moveThumb(float position) {
        const auto travel = trackLength() - thumb().length;
        if (travel > 0) {
            const auto fraction = std::clamp((position - *mGrabOffset) / travel, 0.f, 1.f);
            axis().scrollTo(int(fraction * axis().metrics()->maximum()));
        }
    }
};
}   // namespace detail

struct ScrollArea {
    aui::contract::In<aui::Modifier> modifier;
    AColor accent = colors::SCROLLBAR;
    _<aui::AScrollAreaState> state;

    static _<AViewContainer> render(ScrollArea p, aui::Children content = {}) {
        auto area = aui::makeScrollArea(
            aui::singleContent(std::move(content)), { .state = std::move(p.state) },
            [accent = p.accent](_<AView> viewport, const _<aui::AScrollAreaState>& scrollState) -> _<AView> {
                auto frame = _new<AViewContainer>();
                frame->setLayout(std::make_unique<AAdvancedGridLayout>(2, 2));
                frame->setExpanding();
                frame->setModifier(ass::Padding { layout::SCROLLBAR, 0, 0, layout::SCROLLBAR });
                frame->addView(std::move(viewport));
                frame->addView(_new<detail::Scrollbar>(scrollState, ALayoutDirection::VERTICAL, accent));
                frame->addView(_new<detail::Scrollbar>(scrollState, ALayoutDirection::HORIZONTAL, accent));
                return frame;
            });
        return aui::withModifier(std::move(area), std::move(p.modifier));
    }
};
}   // namespace my_org
/// [scrollAreaKit]
