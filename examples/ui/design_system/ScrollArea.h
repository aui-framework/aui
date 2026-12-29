// SPDX-License-Identifier: MPL-2.0
#pragma once

/// [scrollAreaKit]
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/ASS/Property/Border.h>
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
        const auto thickness = int(10_dp);
        setFixedSize(isVertical() ? glm::ivec2 { thickness, 0 } : glm::ivec2 { 0, thickness });
        setExpanding(isVertical() ? glm::ivec2 { 0, 1 } : glm::ivec2 { 1, 0 });
        connect(axis().metrics().changed, this, [this] { redraw(); });
    }

    bool consumesClick(const glm::ivec2&) override { return true; }

    void render(ARenderContext context) override {
        AView::render(context);
        context.render.rectangle(ASolidBrush { mAccent.transparentize(0.85f) }, {}, getSize());
        const auto [start, length] = thumb();
        const auto origin = isVertical() ? glm::vec2 { 0, start } : glm::vec2 { start, 0 };
        const auto size = isVertical() ? glm::vec2 { getWidth(), length } : glm::vec2 { length, getHeight() };
        context.render.rectangle(ASolidBrush { mAccent }, origin, size);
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
        const auto length =
            metrics.maximum() == 0
                ? extent
                : std::clamp(
                      extent * metrics.viewportSize / metrics.contentSize, std::min<float>(10_dp, extent), extent);
        const auto start = metrics.maximum() == 0 ? 0.f : (extent - length) * metrics.position / metrics.maximum();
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
    aui::ModifierArg modifier;
    AColor accent = 0x567d64_rgb;
    _<aui::AScrollAreaState> state;

    static _<AViewContainer> render(ScrollArea p, aui::Children content = {}) {
        auto area = aui::makeScrollArea(
            aui::singleContent(std::move(content)), { .state = std::move(p.state) },
            [accent = p.accent](_<AView> viewport, const _<aui::AScrollAreaState>& scrollState) -> _<AView> {
                auto frame = _new<AViewContainer>();
                frame->setLayout(std::make_unique<AAdvancedGridLayout>(2, 2));
                frame->setExpanding();
                frame->setModifier(
                    aui::Modifier {} | ass::BackgroundSolidV2 { AColor::WHITE } | ass::Border { 2_dp, accent } |
                    ass::Padding { 8_dp });
                frame->addView(std::move(viewport));
                frame->addView(_new<detail::Scrollbar>(scrollState, ALayoutDirection::VERTICAL, accent));
                frame->addView(_new<detail::Scrollbar>(scrollState, ALayoutDirection::HORIZONTAL, accent));
                return frame;
            });
        std::move(p.modifier).bindTo(AUI_SLOT(area)::setModifier);
        return area;
    }
};
}   // namespace my_org
/// [scrollAreaKit]
