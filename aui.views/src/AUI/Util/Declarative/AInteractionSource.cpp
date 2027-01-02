// SPDX-License-Identifier: MPL-2.0
#include "InteractionBinding.h"
#include "ModifierData.h"
#include <AUI/Render/RenderHints.h>
#include <AUI/View/AView.h>
#include <ranges>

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
    const auto depth = target.layout.size();
    target.clickable |= suffix.clickable();
    if (!target.interactions && depth == 0) {
        target.interactions = suffix.data().interactions;
        return;
    }
    auto& options = writableInteractions();
    const auto& other = *suffix.data().interactions;
    for (const auto& click : other.clickables) {
        options.clickables << aui::detail::InteractionOptions::Click { depth + click.depth, click.property };
    }
    if (other.indication) {
        options.indication = other.indication;
        options.indicationDepth = depth + other.indicationDepth;
    }
}

Modifier& Modifier::setIndicationFactory(IndicationFactory factory) {
    auto& options = writableInteractions();
    options.indication = std::move(factory);
    options.indicationDepth = data().layout.size();
    return *this;
}

Modifier operator|(Modifier modifier, Clickable clickable) {
    auto& options = modifier.writableInteractions();
    options.clickables << aui::detail::InteractionOptions::Click {
        modifier.data().layout.size(), std::move(clickable),
    };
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

namespace aui::detail {
InteractionBinding::~InteractionBinding() { reset(); }

bool InteractionBinding::Target::contains(glm::vec2 position, AOptional<glm::ivec2> size) const {
    const auto origin = glm::vec2(insets.leftTop());
    const bool pastOrigin = position.x >= origin.x && position.y >= origin.y;
    if (!size) {
        // Direct input to an unlaid-out view has no right or bottom edge.
        return insets == ABoxFields {} || pastOrigin;
    }
    const auto end = glm::vec2(*size - glm::ivec2(insets.right, insets.bottom));
    return pastOrigin && position.x < end.x && position.y < end.y;
}

void InteractionBinding::setTarget(
    _<Target>& current, Interaction::Type enter, Interaction::Type exit, const auto& desired) {
    if (current == desired()) {
        return;
    }
    if (auto previous = std::exchange(current, nullptr)) {
        dispatch(previous, { exit });
    }
    // Exit listeners can change the modifier or move the pointer again.
    if (!current) {
        if (auto target = desired()) {
            current = target;
            dispatch(target, { enter });
        }
    }
}

bool InteractionBinding::update(AView& view, const ass::Modifier& modifier) {
    const auto options = modifier.data().interactions;
    const bool changedOptions = mOptions != options;
    if (changedOptions) {
        auto previous = std::move(mTargets);
        for (std::size_t i = 0; i < options->clickables.size(); ++i) {
            const auto& click = options->clickables[i].property;
            auto target = i < previous.size() && previous[i]->source == click.interactionSource
                ? previous[i] : _new<Target>();
            target->source = click.interactionSource;
            target->onClick = click.onClick;
            mTargets << std::move(target);
        }
        const bool keepStandalone = previous.empty() && mTargets.empty() && options->indication;
        auto retained = [&](const _<Target>& target) {
            return (keepStandalone && target == mIndicationTarget) ||
                   std::ranges::find(mTargets, target) != mTargets.end();
        };
        ASmallVector<Press, 1> removed;
        auto previousPresses = std::exchange(mPresses, {});
        for (auto& press : previousPresses) {
            auto& destination = retained(press.target) ? mPresses : removed;
            destination << std::move(press);
        }
        for (const auto& press : removed) {
            dispatch(press.target, { Interaction::CANCEL, press.pointer, press.localPosition });
        }
        if (mHoverTarget && !retained(mHoverTarget)) {
            setTarget(mHoverTarget, Interaction::HOVER_ENTER, Interaction::HOVER_EXIT, [] {
                return _<Target> {};
            });
        }
        if (mFocusTarget && !retained(mFocusTarget)) {
            setTarget(mFocusTarget, Interaction::FOCUS, Interaction::UNFOCUS, [] {
                return _<Target> {};
            });
        }

        mOptions = options;
        const bool hasHandler = std::ranges::any_of(mTargets, [](const auto& target) { return bool(target->onClick); });
        if (hasHandler && !mClick.value) {
            mClick = connect(view.clicked, [this] {
                auto action = [&]() -> std::function<void()> {
                    if (auto pointerAction = std::exchange(mPointerAction, {})) {
                        return std::move(*pointerAction);
                    }
                    for (const auto& target : mTargets | std::views::reverse) {
                        if (target->onClick) {
                            return target->onClick;
                        }
                    }
                    return {};
                }();
                if (action) {
                    action();
                }
            });
        } else if (!hasHandler) {
            mClick = nullptr;
            cancelKey();
        }

        mIndication = options->indication ? options->indication(view, std::move(mIndication)) : nullptr;
        auto source = mIndication ? mIndication->interactionSource() : nullptr;
        if (!mIndication || source) {
            mIndicationTarget = nullptr;
        } else if (!mTargets.empty()) {
            mIndicationTarget = mTargets.back();
            source = mIndicationTarget->source;
        } else if (!keepStandalone || !mIndicationTarget) {
            mIndicationTarget = _new<Target>();
        }
        if (mIndicationSource != source) {
            mEvents = nullptr;
            mIndicationSource = std::move(source);
            if (mIndicationSource) {
                mEvents = connect(mIndicationSource->interaction, [this](const Interaction& event) {
                    indicate(event, mIndicationTarget ? mIndicationTarget->insets.leftTop() : glm::ivec2 {});
                });
            }
        }
    }

    const auto size = view.getSize();
    bool changedClickableInsets = false;
    for (std::size_t i = 0; i < mTargets.size(); ++i) {
        const auto insets = modifier.insets(options->clickables[i].depth);
        changedClickableInsets |= std::exchange(mTargets[i]->insets, insets) != insets;
    }
    bool changedBounds = (std::exchange(mViewSize, size) != size) || changedClickableInsets;
    mIndicationInsets = modifier.insets(options->indicationDepth);
    if (mIndicationTarget && mTargets.empty()) {
        changedBounds |= std::exchange(mIndicationTarget->insets, mIndicationInsets) != mIndicationInsets;
    }
    const auto observeView = [&] {
        return mIndicationTarget ||
               std::ranges::any_of(mTargets, [](const auto& target) { return bool(target->source); });
    };
    if (!mObservingView && changedOptions && observeView()) {
        mObservingView = true;
        connect(view.hoveredState, [this](bool value) { hover(value); });
        connect(view.focusState, [this](bool value) { focus(value); });
        connect(view.geometryChanged, [this](glm::ivec2, glm::ivec2 size) {
            mViewSize = size;
            refreshHover();
        });
        mHovered = *view.enabled() && view.isMouseHover();
        mFocused = *view.enabled() && view.isFocused();
    }
    if (changedOptions || changedBounds) {
        refreshHover();
    }
    if (changedOptions) {
        refreshFocus();
    }
    return changedClickableInsets;
}

_<InteractionBinding::Target> InteractionBinding::targetAt(glm::vec2 position, AOptional<glm::ivec2> size) const {
    if (mDetached) {
        return nullptr;
    }
    for (const auto& target : mTargets | std::views::reverse) {
        if (target->contains(position, size)) {
            return target;
        }
    }
    if (mTargets.empty() && mIndicationTarget && mIndicationTarget->contains(position, size)) {
        return mIndicationTarget;
    }
    return nullptr;
}

_<InteractionBinding::Target> InteractionBinding::defaultTarget() const {
    return mTargets.empty() ? mIndicationTarget : mTargets.back();
}

bool InteractionBinding::hitsClickable(glm::vec2 position, glm::ivec2 size) const {
    return !mTargets.empty() && bool(targetAt(position, size));
}

void InteractionBinding::dispatch(const _<Target>& target, Interaction event) {
    if (const auto source = target->source) {
        source->publish(event);
    } else if (mIndicationTarget == target) {
        indicate(event, target->insets.leftTop());
    }
}

void InteractionBinding::indicate(Interaction event, glm::ivec2 sourceOrigin) {
    if (mIndication) {
        if (event.type == Interaction::PRESS || event.type == Interaction::RELEASE ||
            event.type == Interaction::CANCEL) {
            event.position += glm::vec2(sourceOrigin - mIndicationInsets.leftTop());
        }
        mIndication->onInteraction(event);
    }
}

void InteractionBinding::refreshHover() {
    setTarget(mHoverTarget, Interaction::HOVER_ENTER, Interaction::HOVER_EXIT, [&]() -> _<Target> {
        if (!mHovered || mDetached) {
            return nullptr;
        }
        if (mHoverPosition) {
            return targetAt(*mHoverPosition, mViewSize);
        }
        auto target = defaultTarget();
        // Mouse enter normally arrives immediately before the first move with local coordinates.
        return target && target->insets == ABoxFields {} ? target : nullptr;
    });
}

void InteractionBinding::refreshFocus() {
    setTarget(mFocusTarget, Interaction::FOCUS, Interaction::UNFOCUS, [&] {
        return mFocused && !mDetached ? defaultTarget() : nullptr;
    });
}

void InteractionBinding::hover(bool value) {
    mHovered = value;
    if (!value) {
        mHoverPosition.reset();
    }
    refreshHover();
}

void InteractionBinding::focus(bool value) {
    mFocused = value;
    refreshFocus();
}

void InteractionBinding::move(glm::vec2 position, glm::ivec2 size) {
    mHoverPosition = position;
    mViewSize = size;
    refreshHover();
}

void InteractionBinding::keyDown(AInput::Key key) {
    if (hasAction() && (key == AInput::SPACE || key == AInput::RETURN)) {
        mActivationKey = key;
    }
}

bool InteractionBinding::keyUp(AInput::Key key) {
    if (!mActivationKey || *mActivationKey != key) {
        return false;
    }
    cancelKey();
    return hasAction();
}

void InteractionBinding::press(APointerIndex pointer, glm::vec2 position, AOptional<glm::ivec2> size) {
    if (auto target = targetAt(position, size)) {
        const auto localPosition = position - glm::vec2(target->insets.leftTop());
        mPresses << Press { pointer, localPosition, target };
        dispatch(target, { Interaction::PRESS, pointer, localPosition });
    }
}

std::function<void()> InteractionBinding::release(
    APointerIndex pointer, glm::vec2 position, AOptional<glm::ivec2> size, bool clicked) {
    const auto it = std::ranges::find(mPresses, pointer, &Press::pointer);
    if (it == mPresses.end()) {
        return {};
    }
    const auto target = std::move(it->target);
    mPresses.erase(it);
    clicked = clicked && target->contains(position, size);
    dispatch(target, {
        clicked ? Interaction::RELEASE : Interaction::CANCEL,
        pointer,
        position - glm::vec2(target->insets.leftTop()),
    });
    return clicked ? target->onClick : std::function<void()> {};
}

void InteractionBinding::emitPointerClick(AView& view, std::function<void()> action) {
    auto previous = std::exchange(mPointerAction, AOptional<std::function<void()>>(std::move(action)));
    AUI_DEFER { mPointerAction = std::move(previous); };
    view ^ view.clicked();
}

void InteractionBinding::cancelPresses() {
    auto presses = std::exchange(mPresses, {});
    for (const auto& press : presses) {
        dispatch(press.target, { Interaction::CANCEL, press.pointer, press.localPosition });
    }
}

void InteractionBinding::reset() {
    cancelKey();
    cancelPresses();
    hover(false);
    focus(false);
}

void InteractionBinding::detach() {
    mDetached = true;
    mClick = nullptr;
    reset();
    mEvents = nullptr;
}

void InteractionBinding::draw(IRenderer& render, glm::vec2 size) const {
    if (!mIndication) {
        return;
    }
    if (mIndicationInsets == ABoxFields {}) {
        mIndication->draw(render, size);
        return;
    }
    RenderHints::PushMatrix matrix(render);
    render.setTransform(glm::translate(glm::mat4(1.f), glm::vec3(mIndicationInsets.leftTop(), 0.f)));
    mIndication->draw(render, glm::max(size - glm::vec2(mIndicationInsets.occupiedSize()), glm::vec2 {}));
}
}   // namespace aui::detail
