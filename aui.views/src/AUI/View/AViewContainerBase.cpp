/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "AViewContainerBase.h"
#include "AUI/Common/SharedPtrTypes.h"
#include "AView.h"
#include "AUI/Render/IRenderer.h"
#include <utility>

#include "AUI/Platform/AWindow.h"
#include "AUI/Util/AMetric.h"
#include "AUI/Logging/ALogger.h"
#include "glm/gtc/quaternion.hpp"
#include <AUI/Traits/iterators.h>
#include <AUI/Util/Declarative/LocalValues.h>

static constexpr auto LOG_TAG = "AViewContainerBase";

namespace aui::view::impl {
bool isDefinitelyInvisible(AView& view) {
    if (!(view.getVisibility() & Visibility::FLAG_RENDER_NEEDED)) [[unlikely]] {
        return true;
    }

    // consider anything below this value as effectively "zero" or negligible in terms of opacity.
    view.ensureAssUpdated();
    if (view.getOpacity() < 0.0001f) [[unlikely]] {
        return true;
    }

    return false;
}
}   // namespace aui::view::impl

void AViewContainerBase::onLayout(glm::ivec2 size) {
    AView::onLayout(size);
    AUI_ASSERT(!mRepaintTrap.hasValue());
    mRepaintTrap.emplace();
    AUI_DEFER { mRepaintTrap.reset(); };
    if (mLayout) {
        std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
        if (!lock) {
            throw AException("onLayout: can't ensure safe iteration");
        }
        mLayout->layout(mPadding.left, mPadding.top, size.x - mPadding.horizontal(), size.y - mPadding.vertical());
    }
    if (mRepaintTrap->triggered) {
        // if the trap is triggered during resize, it means at least one view has changed its position or size hence
        // we would like to repaint whole container
        redraw();
    }
    mConsumesClickCache.reset();
}

void AViewContainerBase::drawView(const _<AView>& view, ARenderContext contextOfTheContainer) {
    if (aui::view::impl::isDefinitelyInvisible(*view)) [[unlikely]] {
        return;
    }

    if (view->mPlacement != PlacementState::PLACED) [[unlikely]] {
        return;
    }

    auto contextOfTheView = contextOfTheContainer.withShiftedPosition(-view->getPosition());
    ARect<int> rectOfTheView { .p1 = { 0, 0 }, .p2 = view->getSize() };
    if (!ranges::any_of(contextOfTheView.clippingRects, [&](const auto& r) { return rectOfTheView.isIntersects(r); })) {
        return;
    }

    const auto prevStencilLevel = contextOfTheView.render.getStencilDepth();

    const bool showRedraw = [&] {
        if (view->mRedrawRequested) [[unlikely]] {
            if (auto w = ASurface::current()) [[unlikely]] {
                if (auto& p = w->profiling()) {
                    if (p->highlightRedrawRequests) {
                        return true;
                    }
                }
            }
        }
        return false;
    }();
    AUI_DEFER {
        if (showRedraw) [[unlikely]] {
            auto c = contextOfTheView.render.getColor();
            AUI_DEFER { contextOfTheView.render.setColorForced(c); };
            contextOfTheView.render.rectangle(ASolidBrush { 0x40ff00ff_argb }, view->getPosition(), view->getSize());
        }
    };

    RenderHints::PushState s(contextOfTheView.render);
    glm::mat4 t(1.f);
    view->getTransform(t);
    contextOfTheView.render.setTransform(t);
    contextOfTheView.render.setColor(AColor(1, 1, 1, view->getOpacity()));
    if (view->mRenderToTexture) [[unlikely]] {   // view was prerendered to texture; see AView::markPixelDataInvalid
        view->mRenderToTexture->skipRedrawUntilTextureIsPresented = false;
        // Check invalidArea is not dirty; otherwise we would have to draw the views without render-to-texture
        // optimizations.
        // Unfortunately, we can't quickly refresh the texture here because aui's main render buffer is already in use
        // and contains uncommited data.
        if (view->mRenderToTexture->drawFromTexture) {
            view->mRenderToTexture->rendererInterface->draw(contextOfTheContainer.render);
            return;
        }
    }
    try {
        view->render(contextOfTheView);
        view->postRender(contextOfTheView);
    } catch (const AException& e) {
        ALogger::err(LOG_TAG) << "Unable to render view: " << e;
        contextOfTheView.render.setStencilDepth(prevStencilLevel);
        return;
    }

    {
        auto currentStencilLevel = contextOfTheView.render.getStencilDepth();
        AUI_ASSERT(currentStencilLevel == prevStencilLevel);
    }
}

AViewContainerBase::AViewContainerBase() {}

AViewContainerBase::~AViewContainerBase() {
    mLayout = nullptr;
    auto views = std::move(mViews);
    // Teardown must not dispatch input callbacks into a partially destroyed hierarchy.
    for (const auto& view : views) {
        if (view->mParent == this) {
            view->mParent = nullptr;
        }
    }
    for (const auto& view : views) {
        // An unreferenced subtree will detach its own surviving children during destruction.
        if (view.use_count() > 1 && !view->getParent()) {
            aui::detail::LocalValues::notify(*view);
        }
    }
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    AUI_ASSERTX(bool(lock), "destroying container while it's rendering?");
}

void AViewContainerBase::addViews(AVector<_<AView>> views) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use addViews when render/layout is in progress; please enqueue such operation");
    }
    for (const auto& view : views) {
        adoptView(view, lock);
        view->mParent = this;
        view->mPlacement = PlacementState::PENDING;
        AUI_NULLSAFE(mLayout)->addView(view);
        view->onViewGraphSubtreeChanged();
    }

    if (mViews.empty()) {
        mViews = std::move(views);
    } else {
        mViews.insertAll(std::move(views));
    }
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::addView(const _<AView>& view) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use addView when render/layout is in progress; please enqueue such operation");
    }
    AUI_NULLSAFE(view->mParent)->removeViewImpl(view, lock);
    view->mPlacement = PlacementState::PENDING;
    mViews << view;
    view->mParent = this;
    AUI_NULLSAFE(mLayout)->addView(view);
    view->onViewGraphSubtreeChanged();
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::addViewCustomLayout(const _<AView>& view) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException(
            "can't use addViewCustomLayout when render/layout is in progress; please enqueue such operation");
    }
    adoptView(view, lock);
    mViews << view;
    view->mParent = this;
    view->setSize(view->measure(AConstraints {}));
    view->mPlacement = PlacementState::PENDING;
    AUI_NULLSAFE(mLayout)->addView(view);
    view->onViewGraphSubtreeChanged();
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::addView(size_t index, const _<AView>& view) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use addView when render/layout is in progress; please enqueue such operation");
    }
    adoptView(view, lock);
    view->mPlacement = PlacementState::PENDING;
    mViews.insert(mViews.begin() + index, view);
    view->mParent = this;
    AUI_NULLSAFE(mLayout)->addView(view, index);
    view->onViewGraphSubtreeChanged();
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::setLayout(_unique<ALayout> layout) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use setLayout when render/layout is in progress; please enqueue such operation");
    }
    setLayoutImpl(std::move(layout), lock);
}

void AViewContainerBase::setLayoutImpl(_unique<ALayout> layout, std::unique_lock<ASpinlockMutex>& lock) {
#if AUI_DEBUG
    AUI_ASSERTX(lock.owns_lock(), "setLayout: lock is not owned by the caller");
#endif
    for (const auto& v : mViews) {
        releaseView(*v);
        v->onViewGraphSubtreeChanged();
    }
    mViews.clear();
    mLayout = std::move(layout);
    if (mLayout) {
        mLayout->onAttached(*this);
        onLayoutAttached();
        mViews = mLayout->getAllViews();
        for (const auto& v : mViews) {
            v->mParent = this;
            v->onViewGraphSubtreeChanged();
        }
    }
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::removeView(const _<AView>& view) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use removeView when render/layout is in progress; please enqueue such operation");
    }
    removeViewImpl(view, lock);
}

void AViewContainerBase::removeViewImpl(const _<AView>& view, std::unique_lock<ASpinlockMutex>& lock) {
#if AUI_DEBUG
    AUI_ASSERTX(lock.owns_lock(), "removeView: lock is not owned by the caller");
#endif
    releaseView(*view);
    auto index = mViews.removeFirst(view);
    if (!index)
        return;
    AUI_NULLSAFE(mLayout)->removeView(view, *index);
    view->onViewGraphSubtreeChanged();
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::adoptView(const _<AView>& view, std::unique_lock<ASpinlockMutex>& lock) {
    if (view->mParent != nullptr && view->mParent != this) {
        view->mParent->removeViewImpl(view, lock);
    }
}

void AViewContainerBase::releaseView(AView& view) noexcept {
    if (view.mParent == this) {
        view.mParent = nullptr;
        mPointerEventsMapping.removeIf([&](const auto& entry) { return entry.targetView.lock().get() == &view; });
        view.cancelPointerInput();
    }
}

void AViewContainerBase::removeViews(aui::range<AVector<_<AView>>::const_iterator> views) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use removeViews when render/layout is in progress; please enqueue such operation");
    }
    if (views.empty()) {
        return;
    }
    auto idx = std::distance(mViews.cbegin(), views.begin());
    for (const auto& view : views) {
        releaseView(*view);
        AUI_NULLSAFE(mLayout)->removeView(view, idx);
        view->onViewGraphSubtreeChanged();
    }
    mViews.erase(views.begin(), views.end());
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::removeView(size_t index) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use removeView when render/layout is in progress; please enqueue such operation");
    }
    auto view = std::move(mViews[index]);
    releaseView(*view);
    mViews.removeAt(index);
    if (mLayout)
        mLayout->removeView(view, index);
    view->onViewGraphSubtreeChanged();
    invalidateCaches();
    emit childrenChanged;
}

void AViewContainerBase::render(ARenderContext context) {
    AView::render(context);
    renderChildren(context);
}

void AViewContainerBase::onMouseEnter() { AView::onMouseEnter(); }

void AViewContainerBase::onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) {
    AView::onPointerMove(pos, event);

    auto viewUnderPointer = getViewAt(pos);
    auto targetView = isPressed() ? pointerEventsMapping(event.pointerIndex) : viewUnderPointer;

    if (viewUnderPointer && viewUnderPointer->enabled() && !viewUnderPointer->isMouseEntered()) {
        viewUnderPointer->onMouseEnter();
    }

    if (targetView && targetView->enabled()) {
        auto mousePos = pos - glm::vec2(targetView->getPosition());
        targetView->onPointerMove(mousePos, event);
    }

    for (auto& v : mViews) {
        if (v->isMouseEntered() && v != viewUnderPointer) {
            v->onMouseLeave();
        }
    }
}

void AViewContainerBase::onMouseLeave() {
    AView::onMouseLeave();
    for (auto& view : mViews) {
        if (view->isMouseEntered()) {
            view->onMouseLeave();
        }
    }
}

void AViewContainerBase::onPointerPressed(const APointerPressedEvent& event) {
    AView::onPointerPressed(event);
    if (!isPressed(event.pointerIndex)) {
        return;
    }

    auto p = getViewAt(event.position);
    if (p && p->enabled()) {
        mPointerEventsMapping.push_back(
            { event.pointerIndex, p, isBlockClicksWhenPressed() && p->isBlockClicksWhenPressed() });
        const auto focusPosition = glm::ivec2(event.position - glm::vec2(p->getPosition()));
        if ((!p->hasClickModifier() || p->hasClickModifierAt(focusPosition)) && p->capturesFocus()) {
            p->focus(false);
            if (p->getParent() != this || !p->enabled()) {
                return;
            }

            // A press on a passive decoration must leave the current editor's key route intact.
            // Rebuild the entire path, since a previously focused branch can still remember its own child.
            if (auto container = _cast<AViewContainerBase>(p)) {
                container->setFocusChainTarget({});
            }
            auto childView = p;
            for (auto view = p->getParent(); view; view = view->getParent()) {
                view->setFocusChainTarget(childView);
                childView = aui::ptr::shared_from_this(view);
            }
        }
        auto copy = event;
        copy.position -= p->getPosition();
        p->onPointerPressed(copy);
        // A press handler may have removed the child and its pointer mapping.
        auto pointerEvent = std::find_if(
            mPointerEventsMapping.begin(), mPointerEventsMapping.end(),
            [&](const auto& entry) { return entry.pointerIndex == event.pointerIndex && entry.targetView.lock() == p; });
        if (pointerEvent == mPointerEventsMapping.end()) {
            return;
        }
        pointerEvent->isBlockClicksWhenPressed &= p->isBlockClicksWhenPressed();
        if (auto parent = getParent(); parent && !pointerEvent->isBlockClicksWhenPressed) {
            auto it = std::find_if(
                parent->mPointerEventsMapping.begin(), parent->mPointerEventsMapping.end(),
                [&](const auto& parentPointerEvent) {
                    return parentPointerEvent.pointerIndex == event.pointerIndex;
                });
            if (it != parent->mPointerEventsMapping.end()) {
                it->isBlockClicksWhenPressed = false;
            }
        }
    }
}

void AViewContainerBase::onPointerReleased(const APointerReleasedEvent& event) {
    AView::onPointerReleased(event);

    auto viewUnderPointer = getViewAt(event.position);
    auto targetView = pointerEventsMapping(event.pointerIndex);
    if (!targetView) {
        targetView = viewUnderPointer;
    }

    if (targetView && targetView->enabled() && targetView->isPressed(event.pointerIndex)) {
        auto copy = event;
        copy.position -= targetView->getPosition();
        copy.triggerClick &= viewUnderPointer == targetView;
        targetView->onPointerReleased(copy);
    }

    mPointerEventsMapping.erase(
        std::remove_if(
            mPointerEventsMapping.begin(), mPointerEventsMapping.end(),
            [&](const PointerEventsMapping& v) { return v.pointerIndex == event.pointerIndex; }),
        mPointerEventsMapping.end());
}

void AViewContainerBase::onPointerDoubleClicked(const APointerPressedEvent& event) {
    AView::onPointerDoubleClicked(event);

    auto p = getViewAt(event.position);
    if (p && p->enabled()) {
        auto copy = event;
        copy.position -= p->getPosition();
        p->onPointerDoubleClicked(copy);
    }
}

void AViewContainerBase::onScroll(const AScrollEvent& event) {
    AView::onScroll(event);
    auto p = getViewAt(event.origin);
    if (p && p->enabled()) {
        auto eventCopy = event;
        eventCopy.origin -= p->getPosition();
        p->onScroll(eventCopy);
    }
}

bool AViewContainerBase::consumesClick(const glm::ivec2& pos) {
    if (hasClickModifier()) {
        return hasClickModifierAt(pos);
    }
    if (mConsumesClickCache) {
        if (mConsumesClickCache->position == pos) {
            return mConsumesClickCache->value;
        }
    }

    bool result = false;
    ARaiiHelper onExit = [&] {
        mConsumesClickCache = ConsumesClickCache {
            .position = pos,
            .value = result,
        };
    };

    if (mModifier.chain().hasBackground() || styleProperty(ass::legacy::PropertySlot::BACKGROUND_SOLID) ||
        styleProperty(ass::legacy::PropertySlot::BACKGROUND_IMAGE)) {
        return result = true;
    }
    if (auto p = getViewAt(pos, AViewLookupFlags::ONLY_THAT_CONSUMES_CLICK)) {
        return result = true;
    }
    return false;
}

_<AView> AViewContainerBase::getViewAt(glm::ivec2 pos, ABitField<AViewLookupFlags> flags) const noexcept {
    _<AView> possibleOutput = nullptr;

    for (auto view : aui::reverse_iterator_wrap(mViews)) {
        if (view->mPlacement == PlacementState::OMITTED && !flags.test(AViewLookupFlags::IGNORE_VISIBILITY)) {
            continue;
        }
        auto targetPos = pos - view->getPosition();

        bool hitTest;
        switch (view->getMouseCollisionPolicy()) {
            case MouseCollisionPolicy::DEFAULT:
                hitTest =
                    targetPos.x >= 0 && targetPos.y >= 0 && targetPos.x < view->getSize().x &&
                    targetPos.y < view->getSize().y;
                break;

            case MouseCollisionPolicy::MARGIN:
                hitTest =
                    targetPos.x >= -view->getMargin().left && targetPos.y >= -view->getMargin().top &&
                    targetPos.x < (view->getSize().x + view->getMargin().horizontal()) &&
                    targetPos.y < (view->getSize().y + view->getMargin().vertical());
                break;
        }

        if (hitTest) {
            if (flags.test(AViewLookupFlags::IGNORE_VISIBILITY) ||
                !!(view->getVisibility() & Visibility::FLAG_CONSUME_CLICKS)) {
                if (!possibleOutput && !flags.test(AViewLookupFlags::ONLY_THAT_CONSUMES_CLICK)) {
                    possibleOutput = view;
                }
                if (view->hasClickModifier() ? view->hasClickModifierAt(targetPos) : view->consumesClick(targetPos)) {
                    return view;
                }
            }
        }
    }
    return possibleOutput;
}

_<AView> AViewContainerBase::getViewAtRecursive(glm::ivec2 pos, ABitField<AViewLookupFlags> flags) const noexcept {
    _<AView> target = getViewAt(pos, flags);
    if (!target)
        return nullptr;
    int depth = 0;
    while (auto asContainer = _cast<AViewContainerBase>(target)) {
        pos -= asContainer->getPosition();
        target = asContainer->getViewAt(pos, flags);
        if (!target)
            return asContainer;
    }
    return target;
}

void AViewContainerBase::removeAllViews() {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use removeAllViews when render/layout is in progress; please enqueue such operation");
    }
    removeAllViewsImpl(lock);
}

void AViewContainerBase::removeAllViewsImpl(std::unique_lock<ASpinlockMutex>& lock) {
#if AUI_DEBUG
    AUI_ASSERTX(lock.owns_lock(), "removeAllViews: lock is not owned by the caller");
#endif
    if (mLayout) {
        // using reverse iterator wrap here as vector is not efficient in removing first elements
        std::size_t i = getViews().size();
        for (auto& x : aui::reverse_iterator_wrap(getViews())) {
            mLayout->removeView(x, --i);
        }
    }
    auto views = std::exchange(mViews, {});
    for (const auto& v : views) {
        releaseView(*v);
        v->onViewGraphSubtreeChanged();
    }
    invalidateCaches();
}

void AViewContainerBase::onDpiChanged() {
    AView::onDpiChanged();
    mWantsLayoutUpdate = true;
    for (auto& v : mViews) {
        v->onDpiChanged();
    }
}

void AViewContainerBase::setContents(const _<AViewContainer>& container) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use setLayout when render/layout is in progress; please enqueue such operation");
    }
    // NOLINTBEGIN(clang-diagnostic-potentially-evaluated-expression)
    AUI_ASSERTX(
        typeid(*container.get()) == typeid(AViewContainer),
        "Container passed to setContents should be exact AViewContainer (not derived from). See docs of "
        "AViewContainer::setContents");
    // NOLINTEND(clang-diagnostic-potentially-evaluated-expression)
    setLayoutImpl(std::move(container->mLayout), lock);
    mViews = std::move(container->mViews);
    for (auto& v : mViews) {
        // setLayoutImpl has already attached the children managed by the layout.
        if (v->mParent != this) {
            v->mParent = this;
            v->onViewGraphSubtreeChanged();
        }
    }
    mCustomStyleRule = std::move(container->mCustomStyleRule);
    mAssNames.insertAll(container->mAssNames);
    mStylesResolved = false;
    mAssHelper = nullptr;
    invalidateCaches();
}

void AViewContainerBase::setEnabled(bool enabled) {
    const bool wasEnabled = mEnabled;
    AView::setEnabled(enabled);
    if (mEnabled != wasEnabled) {
        for (const auto& child : mViews) {
            child->notifyParentEnabledStateChanged(mEnabled);
        }
    }
}

void AViewContainerBase::notifyParentEnabledStateChanged(bool enabled) {
    AView::notifyParentEnabledStateChanged(enabled);
    for (const auto& child : mViews) {
        child->notifyParentEnabledStateChanged(mEnabled);
    }
}

bool AViewContainerBase::capturesFocus() {
    return hasClickModifier() && handlesNonMouseNavigation();
}

bool AViewContainerBase::onGesture(const glm::ivec2& origin, const AGestureEvent& event) {
    AView::onGesture(origin, event);
    auto p = getViewAt(origin);
    if (p && p->enabled())
        return p->onGesture(origin - p->getPosition(), event);
    return false;
}

void AViewContainerBase::invalidateHitTest() {
    for (auto ancestor = this; ancestor; ancestor = ancestor->getParent()) {
        ancestor->mConsumesClickCache.reset();
    }
}

void AViewContainerBase::requestPlacement() {
    AUI_ASSERT_UI_THREAD_ONLY();
    if (std::exchange(mWantsLayoutUpdate, true)) {
        return;
    }
    invalidateHitTest();
    if (!enqueueAsLayoutRoot() && getParent()) {
        getParent()->requestPlacement();
    }
    redraw();
}

void AViewContainerBase::requestLayout() {
    AView::requestLayout();
    AUI_NULLSAFE(mLayout)->requestLayout();
}

void AViewContainerBase::invalidateAssHelper() {
    AView::invalidateAssHelper();
    for (const auto& v : mViews) {
        v->invalidateAssHelper();
    }
}

void AViewContainerBase::onKeyDown(AInput::Key key) {
    AView::onKeyDown(key);
    AUI_NULLSAFE(focusChainTarget())->onKeyDown(key);
}

void AViewContainerBase::onKeyRepeat(AInput::Key key) {
    AView::onKeyRepeat(key);
    AUI_NULLSAFE(focusChainTarget())->onKeyRepeat(key);
}

void AViewContainerBase::onKeyUp(AInput::Key key) {
    AView::onKeyUp(key);
    AUI_NULLSAFE(focusChainTarget())->onKeyUp(key);
}

void AViewContainerBase::onCharEntered(AChar c) {
    AView::onCharEntered(c);
    AUI_NULLSAFE(focusChainTarget())->onCharEntered(c);
}

void AViewContainerBase::onClickPrevented() {
    AView::onClickPrevented();
    auto pointerEvents = std::move(mPointerEventsMapping);
    for (const auto& e : pointerEvents) {
        if (auto v = e.targetView.lock(); v && v->enabled() && v->isPressed(e.pointerIndex)) {
            v->onClickPrevented();
        }
    }
}

void AViewContainerBase::invalidateCaches() {
    mConsumesClickCache.reset();
    requestLayout();
    redraw();
}

void AViewContainerBase::onViewGraphSubtreeChanged() {
    AView::onViewGraphSubtreeChanged();
    for (const auto& v : mViews) {
        v->onViewGraphSubtreeChanged();
    }
}

_<AView> AViewContainerBase::pointerEventsMapping(APointerIndex index) {
    auto it = std::find_if(
        mPointerEventsMapping.begin(), mPointerEventsMapping.end(),
        [&](const PointerEventsMapping& v) { return v.pointerIndex == index; });
    if (it == mPointerEventsMapping.end()) {
        return nullptr;
    }
    return it->targetView.lock();
}

void AViewContainerBase::setViews(AVector<_<AView>> views) {
    std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
    if (!lock) {
        throw AException("can't use setViews when render/layout is in progress; please enqueue such operation");
    }
    removeAllViewsImpl(lock);
    views.removeIf([](const _<AView>& v) { return v == nullptr; });
    mViews = std::move(views);

    for (const auto& view : mViews) {
        adoptView(view, lock);
        view->mParent = this;
        view->mPlacement = PlacementState::PENDING;
        if (mLayout) {
            mLayout->addView(view);
        }
        view->onViewGraphSubtreeChanged();
    }
}

glm::ivec2 AViewContainerBase::onIntrinsicMeasure(AConstraints constraints) {
    if (mLayout) {
        std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
        if (!lock) {
            throw AException("Cannot recursively measure a container while iterating its children");
        }
        return mLayout->measure(constraints);
    }
    return AView::onIntrinsicMeasure(constraints);
}

AMinMaxAxis AViewContainerBase::onComputeIntrinsicMinMaxAxis(int height) {
    if (mLayout) {
        std::unique_lock lock(mViewsSafeIteration, std::try_to_lock);
        if (!lock) {
            throw AException("Cannot recursively measure a container while iterating its children");
        }
        return mLayout->computeMinMaxAxis(height);
    }
    return AView::onComputeIntrinsicMinMaxAxis(height);
}

void AViewContainerBase::forceUpdateLayoutRecursively() {
    AView::forceUpdateLayoutRecursively();
    mWantsLayoutUpdate = true;
    for (const auto& view : mViews) {
        view->forceUpdateLayoutRecursively();
    }
    onLayout(getSize());
}

void AViewContainerBase::markPixelDataInvalid(ARect<int> invalidArea) {
    if (mRepaintTrap) {
        mRepaintTrap->triggered = true;
        return;
    }
    AView::markPixelDataInvalid(invalidArea);
}
