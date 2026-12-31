// SPDX-License-Identifier: MPL-2.0
#include "InteractionBinding.h"
#include <AUI/View/AView.h>

namespace ass {
aui::detail::InteractionOptions& Modifier::writableInteractions() {
    auto& options = writable().interactions;
    if (!options) {
        options = _new<aui::detail::InteractionOptions>();
    } else if (options.use_count() > 1) {
        options = _new<aui::detail::InteractionOptions>(*options);
    }
    return *options;
}

void Modifier::appendInteractions(const Modifier& suffix) {
    auto& target = writable();
    if (!target.interactions) {
        target.interactions = suffix.data().interactions;
        target.clickable = suffix.clickable();
        return;
    }
    auto& options = writableInteractions();
    const auto& other = *suffix.data().interactions;
    if (suffix.clickable()) {
        target.clickable = true;
        options.clickable = other.clickable;
    }
    if (other.indication) {
        options.indication = other.indication;
    }
}

Modifier& Modifier::setIndicationFactory(IndicationFactory factory) {
    writableInteractions().indication = std::move(factory);
    return *this;
}

Modifier operator|(Modifier modifier, Clickable clickable) {
    modifier.writableInteractions().clickable = std::move(clickable);
    modifier.writable().clickable = true;
    return modifier;
}
}   // namespace ass

void AInteractionSource::publish(const aui::Interaction& event) {
    // A listener can detach the pressed view. Deliver CANCEL after every listener has received PRESS.
    if (mPending) {
        *mPending << event;
        return;
    }
    AVector<aui::Interaction> pending;
    mPending = &pending;
    AUI_DEFER { mPending = nullptr; };
    deliver(event);
    for (std::size_t i = 0; i < pending.size(); ++i) {
        deliver(pending[i]);
    }
}

void AInteractionSource::deliver(aui::Interaction event) {
    using aui::Interaction;
    switch (event.type) {
        case Interaction::HOVER_ENTER: mHovers += 1u; break;
        case Interaction::HOVER_EXIT: mHovers -= 1u; break;
        case Interaction::PRESS: mPresses += 1u; break;
        case Interaction::RELEASE:
        case Interaction::CANCEL: mPresses -= 1u; break;
        case Interaction::FOCUS: mFocuses += 1u; break;
        case Interaction::UNFOCUS: mFocuses -= 1u; break;
    }
    emit interaction(event);
}

namespace aui {
namespace detail {
InteractionBinding::~InteractionBinding() { reset(); }

void InteractionBinding::update(AView& view, const ass::Modifier& modifier) {
    const auto options = modifier.data().interactions;
    if (mOptions == options) {
        return;
    }
    const auto& source = options->clickable.interactionSource;
    const bool changedSource = !mOptions || mOptions->clickable.interactionSource != source;
    const bool observe = source || options->indication;
    const bool changedObserver = changedSource || (!source && bool(mIndication) != observe);
    if (mOptions && changedObserver) {
        reset();
    }
    mOptions = options;
    if (mOptions->clickable.onClick && !mClick.value) {
        mClick = connect(view.clicked, [this] {
            auto current = mOptions;
            current->clickable.onClick();
        });
    } else if (!mOptions->clickable.onClick) {
        mClick = nullptr;
    }
    auto previousSource = mIndication ? mIndication->interactionSource() : nullptr;
    mIndication = mOptions->indication ? mOptions->indication(view, std::move(mIndication)) : nullptr;
    auto indicationSource = mIndication ? mIndication->interactionSource() : nullptr;
    if (changedSource || previousSource != indicationSource || !mIndication) {
        mEvents = nullptr;
    }
    const auto& events = indicationSource ? indicationSource : source;
    if (mIndication && events && !mEvents.value) {
        mEvents = connect(events->interaction, [this](const Interaction& event) {
            mIndication->onInteraction(event);
        });
    }
    if (!observe || (indicationSource && !source)) {
        return;
    }
    if (!mObservingView) {
        mObservingView = true;
        connect(view.hoveredState, [this](bool value) { hover(value); });
        connect(view.focusState, [this](bool value) { focus(value); });
    }
    if (changedObserver && *view.enabled()) {
        hover(view.isMouseHover());
        focus(view.isFocused());
    }
}

void InteractionBinding::dispatch(Interaction event) {
    if (auto source = mOptions->clickable.interactionSource) {
        source->publish(event);
    } else if (mIndication && !mEvents.value) {
        // The private path has a single consumer. No source or subscriptions are required.
        mIndication->onInteraction(event);
    }
}

void InteractionBinding::hover(bool value) {
    if (std::exchange(mHovered, value) != value) {
        dispatch({ value ? Interaction::HOVER_ENTER : Interaction::HOVER_EXIT });
    }
}

void InteractionBinding::focus(bool value) {
    if (std::exchange(mFocused, value) != value) {
        dispatch({ value ? Interaction::FOCUS : Interaction::UNFOCUS });
    }
}

void InteractionBinding::press(APointerIndex pointer, glm::vec2 position) {
    if ((!mIndication || mEvents.value) && !mOptions->clickable.interactionSource) {
        return;
    }
    Interaction event { Interaction::PRESS, pointer, position };
    mPresses << event;
    dispatch(event);
}

void InteractionBinding::release(APointerIndex pointer, glm::vec2 position, bool clicked) {
    auto it = std::find_if(mPresses.begin(), mPresses.end(), [&](const auto& p) { return p.pointerIndex == pointer; });
    if (it == mPresses.end()) {
        return;
    }
    mPresses.erase(it);
    dispatch({ clicked ? Interaction::RELEASE : Interaction::CANCEL, pointer, position });
}

void InteractionBinding::cancelPresses() {
    auto presses = std::exchange(mPresses, {});
    for (auto event : presses) {
        event.type = Interaction::CANCEL;
        dispatch(event);
    }
}

void InteractionBinding::reset() {
    cancelPresses();
    hover(false);
    focus(false);
}

void InteractionBinding::draw(IRenderer& render, glm::vec2 size) const {
    if (mIndication) {
        mIndication->draw(render, size);
    }
}
}   // namespace detail
}   // namespace aui
