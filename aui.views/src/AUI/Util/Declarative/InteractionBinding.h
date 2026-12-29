// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/ASS/Property/Clickable.h>

namespace aui::detail {
struct InteractionOptions {
    ass::Clickable clickable;
    ass::Modifier::IndicationFactory indication;
};

class InteractionBinding final : public AObject {
public:
    ~InteractionBinding() override;
    void update(AView& view, const ass::Modifier& modifier);
    void press(APointerIndex pointer, glm::vec2 position);
    void release(APointerIndex pointer, glm::vec2 position, bool clicked);
    void cancelPresses();
    void reset();
    void draw(IRenderer& render, glm::vec2 size) const;

private:
    _<InteractionOptions> mOptions;
    std::unique_ptr<Indication> mIndication;
    AAbstractSignal::AutoDestroyedConnection mClick;
    AAbstractSignal::AutoDestroyedConnection mEvents;
    ASmallVector<Interaction, 1> mPresses;
    bool mObservingView = false;
    bool mHovered = false;
    bool mFocused = false;

    void hover(bool value);
    void focus(bool value);
    void dispatch(Interaction event);
};
}   // namespace aui::detail
