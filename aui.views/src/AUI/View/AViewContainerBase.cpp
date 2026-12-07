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
#include <AUI/Render/APaint.hpp>
#include <AUI/Render/ACanvas.hpp>
#include <utility>

#include "AUI/Platform/AWindow.h"
#include "AUI/Util/AMetric.h"
#include "AUI/Logging/ALogger.h"
#include "glm/gtc/quaternion.hpp"
#include <AUI/Traits/iterators.h>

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

ARect<int> transformedBounds(const glm::mat4& transform, const ARect<int>& rect) {
    glm::vec2 min(std::numeric_limits<float>::max());
    glm::vec2 max(std::numeric_limits<float>::lowest());
    for (const auto corner : {glm::ivec2(rect.p1.x, rect.p1.y), glm::ivec2(rect.p2.x, rect.p1.y),
                              glm::ivec2(rect.p1.x, rect.p2.y), glm::ivec2(rect.p2.x, rect.p2.y)}) {
        const auto point = glm::vec2(transform * glm::vec4(corner, 0.f, 1.f));
        min = glm::min(min, point);
        max = glm::max(max, point);
    }
    return { glm::ivec2(glm::floor(min)), glm::ivec2(glm::ceil(max)) };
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

void AViewContainerBase::drawView(const _<AView>& view, ARenderContext ctx) {
    if (aui::view::impl::isDefinitelyInvisible(*view)) [[unlikely]] {
        return;
    }

    if (view->mSkipUntilLayoutUpdate) [[unlikely]] {
        return;
    }

    // culling has to consider where the view is shown, not where the layout has put it
    auto bounds = ARect<int>::fromTopLeftPositionAndSize(glm::ivec2(-8), view->getSize() + 16);
    const auto transform = view->getStyleTransform();
    const bool transformed = transform != glm::mat4(1.f);
    if (transformed) {
        if (glm::abs(glm::determinant(transform)) < 1e-6f) {
            return;   // scaled down to nothing
        }
        bounds = aui::view::impl::transformedBounds(transform, bounds);
    }
    bounds.translate(view->getPosition());
    if (!ctx.clipRect.isIntersects(ARect<float> { glm::vec2(bounds.p1), glm::vec2(bounds.p2) })) {
        return;
    }

    auto saved = ctx.canvas.save();
    ctx.canvas.setOpacity(ctx.canvas.getOpacity() * view->getOpacity());

    auto shiftedContext = ctx.withShiftedPosition(view->getPosition());
    if (transformed) {
        // the clip rect is relative to the view's coordinate space, which is transformed
        const auto& clip = shiftedContext.clipRect;
        const auto local = aui::view::impl::transformedBounds(
            glm::inverse(transform), { glm::ivec2(glm::floor(clip.p1)), glm::ivec2(glm::ceil(clip.p2)) });
        shiftedContext.clipRect = { glm::vec2(local.p1), glm::vec2(local.p2) };
    }

    try {
        view->render(shiftedContext);
        view->postRender(shiftedContext);
    } catch (const AException& e) {
        ALogger::err(LOG_TAG) << "Unable to render view: " << e;
        return;
    }

    ctx.canvas.restore(saved);
}

AViewContainerBase::AViewContainerBase() {}

AViewContainerBase::~AViewContainerBase() {
    mLayout = nullptr;
    for (auto& view : mViews) {
        releaseView(*view);
    }
    // Stylesheet::inst().invalidateCache();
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
        view->mSkipUntilLayoutUpdate = true;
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
    view->mSkipUntilLayoutUpdate = true;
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
    view->mSkipUntilLayoutUpdate = true;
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
    view->mSkipUntilLayoutUpdate = true;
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
    }
    mViews.clear();
    mLayout = std::move(layout);
    if (mLayout) {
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
    if (mOverflow == AOverflow::HIDDEN || mOverflow == AOverflow::HIDDEN_FROM_THIS) {
        //context.clipRect = context.clipRect.intersect(ARect<float>::fromTopLeftPositionAndSize({0, 0}, getSize()));
    }
    AView::render(context);
    renderChildren(context);
}

void AViewContainerBase::onMouseEnter() { AView::onMouseEnter(); }

void AViewContainerBase::onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) {
    AView::onPointerMove(pos, event);

    auto viewUnderPointer = getViewAt(pos);
    auto targetView = isPressed() ? pointerEventsMapping(event.pointerIndex) : viewUnderPointer;

    if (viewUnderPointer && !viewUnderPointer->isMouseEntered()) {
        viewUnderPointer->onMouseEnter();
    }

    if (targetView) {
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

    // discard focus chain target for proper updating of focus chain targets when moving from child to parent
    mFocusChainTarget.reset();

    auto p = getViewAt(event.position);
    if (p && p->enabled()) {
        mPointerEventsMapping.push_back(
            { event.pointerIndex, p, isBlockClicksWhenPressed() && p->isBlockClicksWhenPressed() });
        auto& pointerEvent = mPointerEventsMapping.back();
        pointerEvent.isBlockClicksWhenPressed &= isBlockClicksWhenPressed();
        if (p->capturesFocus()) {
            p->focus(false);

            // updating focus chain targets for views between p and first (maybe indirect) parent view of p that
            // captures focus
            auto childView = p;
            for (auto view = p->getParent(); view; view = view->getParent()) {
                if (view->focusChainTarget() == childView) {
                    break;
                }
                view->setFocusChainTarget(childView);
                childView = aui::ptr::shared_from_this(view);
            }
        }
        auto copy = event;
        copy.position -= p->getPosition();
        p->onPointerPressed(copy);
        pointerEvent.isBlockClicksWhenPressed &= p->isBlockClicksWhenPressed();
        if (auto parent = getParent(); parent && !pointerEvent.isBlockClicksWhenPressed) {
            auto it = std::find_if(
                parent->mPointerEventsMapping.begin(), parent->mPointerEventsMapping.end(),
                [&](const auto& parentPointerEvent) {
                    return parentPointerEvent.pointerIndex == pointerEvent.pointerIndex;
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

    if (targetView && targetView->enabled() && targetView->isPressed()) {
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
    if (mConsumesClickCache) {
        if (mConsumesClickCache->position == pos) {
            return mConsumesClickCache->value;
        }
    }

    AView::consumesClick(pos);

    bool result = false;
    ARaiiHelper onExit = [&] {
        mConsumesClickCache = ConsumesClickCache {
            .position = pos,
            .value = result,
        };
    };

    // has layout check
    if (mAss[int(ass::prop::PropertySlot::BACKGROUND_SOLID)] || mAss[int(ass::prop::PropertySlot::BACKGROUND_IMAGE)]) {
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
                if (view->consumesClick(targetPos)) {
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
            releaseView(*x);
        }
    }
    auto views = std::exchange(mViews, {});
    for (const auto& v : views) {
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
        v->mParent = this;
    }
    mCustomStyleRule = std::move(container->mCustomStyleRule);
    mAssNames.insertAll(container->mAssNames);
    mAssHelper = nullptr;
    invalidateCaches();
}

void AViewContainerBase::setEnabled(bool enabled) {
    if (this->enabled() == enabled) [[unlikely]] {
        return;
    }
    AView::setEnabled(enabled);
    notifyParentEnabledStateChanged(enabled);
}

void AViewContainerBase::notifyParentEnabledStateChanged(bool enabled) {
    enabled &= mDirectlyEnabled;
    AView::notifyParentEnabledStateChanged(enabled);
    for (auto& v : mViews) {
        v->notifyParentEnabledStateChanged(enabled);
    }
}

bool AViewContainerBase::capturesFocus() {
    return false;   // we don't want every single container to catch focus.
}

bool AViewContainerBase::onGesture(const glm::ivec2& origin, const AGestureEvent& event) {
    AView::onGesture(origin, event);
    auto p = getViewAt(origin);
    if (p && p->enabled())
        return p->onGesture(origin - p->getPosition(), event);
    return false;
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
        view->mSkipUntilLayoutUpdate = true;
        if (mLayout)
            mLayout->addView(view);
    }
}

glm::ivec2 AViewContainerBase::onIntrinsicMeasure(AConstraints constraints) {
    if (mLayout)
        return mLayout->measure(constraints);
    return AView::onIntrinsicMeasure(constraints);
}

AMinMaxAxis AViewContainerBase::onComputeIntrinsicMinMaxAxis(int height) {
    if (mLayout)
        return mLayout->computeMinMaxAxis(height);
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
    AView::markPixelDataInvalid(invalidArea);
}
