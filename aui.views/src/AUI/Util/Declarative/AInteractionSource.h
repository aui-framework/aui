// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Common/AProperty.h>
#include <AUI/Common/AVector.h>
#include <AUI/Event/APointerIndex.h>
#include <glm/vec2.hpp>

class AView;
class IRenderer;

namespace aui {
namespace detail {
class InteractionBinding;
}

/** A press ends with RELEASE or CANCEL. Positions are local pixels. */
struct Interaction {
    enum Type { HOVER_ENTER, HOVER_EXIT, PRESS, RELEASE, CANCEL, FOCUS, UNFOCUS };
    Type type;
    APointerIndex pointerIndex {};
    glm::vec2 position {};
};

}   // namespace aui

/**
 * @brief Shared input state for one or more clickable views.
 * @details
 * Read the three predicates in AUI_REACT, or observe the interaction signal for individual contacts.
 * A shared source stays pressed until the last pointer is released or cancelled.
 */
class API_AUI_VIEWS AInteractionSource final : public AObject {
    friend class aui::detail::InteractionBinding;

public:
    [[nodiscard]] bool pressed() const noexcept { return *mPresses != 0; }
    [[nodiscard]] bool hovered() const noexcept { return *mHovers != 0; }
    [[nodiscard]] bool focused() const noexcept { return *mFocuses != 0; }

signals:
    emits<aui::Interaction> interaction;

private:
    AProperty<unsigned> mPresses = 0u;
    AProperty<unsigned> mHovers = 0u;
    AProperty<unsigned> mFocuses = 0u;
    AVector<aui::Interaction>* mPending = nullptr;

    void publish(const aui::Interaction& event);
    void deliver(aui::Interaction event);
};

namespace aui {
/** A visual response to user input. Each view owns its own instance. */
class Indication {
public:
    virtual ~Indication() = default;
    /** An explicit source lets a passive surface observe a separate touch target. */
    [[nodiscard]] virtual _<AInteractionSource> interactionSource() const { return nullptr; }
    virtual void onInteraction(const Interaction& event) = 0;
    /** Properties read here automatically request a repaint when they change. */
    virtual void draw(IRenderer& render, glm::vec2 size) const = 0;
};
}   // namespace aui
