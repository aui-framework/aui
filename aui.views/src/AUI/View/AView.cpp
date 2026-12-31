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

#include "AView.h"
#include <AUI/Platform/IRenderingContext.h>
#include <AUI/Render/ACanvas.hpp>
#include <AUI/Render/ARender/ADrawList.hpp>
#include <AUI/Render/ARender/ADisplayListCanvas.hpp>
#include <AUI/Render/ARender/AUIRenderer.h>
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ITexture.h>

#include <exception>
#include <limits>
#include <stack>
#include <tuple>
#include <memory>
#include <glm/gtc/matrix_transform.hpp>
#include <AUI/Common/AException.h>
#include <AUI/Common/IStringable.h>
#include <AUI/Enum/Visibility.h>
#include <AUI/Render/IRenderer.h>
#include <AUI/Util/ATokenizer.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Url/AUrl.h>
#include <AUI/Render/RenderHints.h>
#include <AUI/Animator/AAnimator.h>
#include <AUI/IO/AStringStream.h>
#include <AUI/Util/kAUI.h>
#include <AUI/ASS/AStylesheet.h>
#include <AUI/Traits/memory.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Traits/callables.h>
#include <AUI/Traits/iterators.h>
#include <AUI/Action/AMenu.h>
#include <AUI/Platform/ADesktop.h>
#include <AUI/Platform/AFontManager.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Util/Factory.h>
#include <AUI/View/ALabel.h>

// windows.h
#undef max
#undef min

static const ALogCategory LOG_TAG { "AView" };

ASurface* AView::getWindow() const {
    AView* parent = nullptr;

    for (AView* target = const_cast<AView*>(this); target; target = target->mParent) {
        parent = target;
    }

    return dynamic_cast<ASurface*>(parent);
}

AView::AView() {
    AUI_ASSERT_UI_THREAD_ONLY()
    aui::zero(mAss);
    setSlotsCallsOnlyOnMyThread(true);
}

AView::~AView() { AUI_ASSERT_UI_THREAD_ONLY(); }

glm::mat4 AView::getStyleTransform() const {
    glm::mat4 result(1.f);
    // the order of the slots is the order renderFor of these properties is called in
    for (auto slot : {ass::prop::PropertySlot::TRANSFORM_OFFSET, ass::prop::PropertySlot::TRANSFORM_ROTATE,
                      ass::prop::PropertySlot::TRANSFORM_SCALE}) {
        if (auto property = mAss[int(slot)]) {
            property->applyTransform(result, getSize());
        }
    }
    return result;
}

void AView::redraw() {
    AUI_ASSERT_UI_THREAD_ONLY();
    static constexpr auto EXTRA_OFFSET = 8;
    auto invalidRect =
        ARect<int>::fromTopLeftPositionAndSize(glm::ivec2(-EXTRA_OFFSET), getSize() + glm::ivec2(EXTRA_OFFSET * 2));
    for (auto s : mAss) {
        AUI_NULLSAFE(s)->updateInvalidPixelRect(invalidRect);
    }
    markPixelDataInvalid(invalidRect);
    mRedrawRequested = true;
}

void AView::requestLayout() {
    AUI_ASSERT_UI_THREAD_ONLY();
    if (mLayoutGuard.is_locked()) {
        return;
        // throw AException("AView::requestLayout() is forbidden during AView::onLayout");
    }
    mWantsLayoutUpdate = true;
    mLastLayoutSize = glm::ivec2(-1, -1);
    mMeasureCache.clear();
    mMinMaxSizesCache.clear();
    if (std::exchange(mLayoutContributionChanged, false)) {
        AUI_NULLSAFE(mParent)->requestLayout();
        return;
    }
    if (!static_cast<bool>(getVisibility() & Visibility::FLAG_CONSUME_SPACE)) {
        return;
    }
    if (isLayoutBoundary() && enqueueAsLayoutRoot()) {
        return;
    }
    AUI_NULLSAFE(mParent)->requestLayout();
}

bool AView::enqueueAsLayoutRoot() {
    if (mPendingLayoutRoot) {
        return true;
    }
    auto surface = getWindow();
    if (surface == nullptr || surface == this) {
        return false;
    }
    if (weak_from_this().expired()) {
        return false;
    }
    surface->enqueueLayoutRoot(*this);
    return true;
}

void AView::postRender(ARenderContext ctx) {
    if (mAnimator) {
        mAnimator->postRender(this, ctx.canvas);
    }
    emit redrawn;
}

void AView::render(ARenderContext ctx) {
    if (mAnimator) {
        mAnimator->animate(this, ctx.canvas);
    }

    // ensureAssUpdated();

    // draw list
    for (unsigned i = 0; i <= int(ass::prop::PropertySlot::SHADOW); ++i) {
        if (i == int(ass::prop::PropertySlot::BACKGROUND_EFFECT))
            continue;
        if (auto w = mAss[i]) {
            w->renderFor(this, ctx);
        }
    }

    // HIDDEN_FROM_THIS clips the view's own styles as well as its children
    if (mOverflow == AOverflow::HIDDEN_FROM_THIS) {
        pushOverflowMask(ctx);
    }

    // draw list
    for (unsigned i = unsigned(ass::prop::PropertySlot::SHADOW) + 1u; i < unsigned(ass::prop::PropertySlot::COUNT);
         ++i) {
        if (i == int(ass::prop::PropertySlot::BACKGROUND_EFFECT))
            continue;
        if (auto w = mAss[i]) {
            w->renderFor(this, ctx);
        }
    }

    // HIDDEN clips the children only
    if (mOverflow == AOverflow::HIDDEN) {
        pushOverflowMask(ctx);
    }

    if (auto w = mAss[int(ass::prop::PropertySlot::BACKGROUND_EFFECT)]) {
        w->renderFor(this, ctx);
    }
    mRedrawRequested = false;
}

void AView::pushOverflowMask(ARenderContext ctx) {
    const auto bounds = ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, getSize());
    switch (mOverflowMask) {
        case AOverflowMask::ROUNDED_RECT:
            ctx.canvas.pushClipRoundedRect(bounds, getBorderRadius());
            return;
        case AOverflowMask::RECT:
            ctx.canvas.pushClipRect(bounds);
            return;
        case AOverflowMask::BACKGROUND_IMAGE_ALPHA:
            break;
    }

    if (glm::any(glm::equal(getSize(), glm::ivec2(0)))) {
        // nothing to make a mask of, and nothing inside of it is visible
        mMaskTexture = nullptr;
        ctx.canvas.pushClipRect(bounds);
        return;
    }
    if (!mMaskTexture || mMaskTexture->getSize() != glm::u32vec2(getSize())) {
        mMaskTexture = ctx.backend.createTexture(getSize(), APixelFormat::R8_UNORM);
        mRedrawRequested = true;
    }
    if (mRedrawRequested) {
        // a single channel target keeps the alpha of what is drawn to it
        auto pass = ctx.backend.beginOffscreen(mMaskTexture);
        auto maskContext = pass->context();
        maskContext.canvas.clear();
        if (auto backgroundImage = mAss[int(ass::prop::PropertySlot::BACKGROUND_IMAGE)]) {
            backgroundImage->renderFor(this, maskContext);
        }
        ctx.backend.endOffscreen(std::move(pass));
    }
    ctx.canvas.pushMask(mMaskTexture, glm::vec4(0.f, 0.f, getSize()));
}

static void walkToParentStack(AView* view, aui::invocable<AView*> auto&& callback) {
    if (view == nullptr) {
        return;
    }
    walkToParentStack(view->getParent(), callback);
    callback(view);
}

void AView::invalidateAllStyles() {
    AUI_ASSERTX(mAssHelper != nullptr, "invalidateAllStyles requires mAssHelper to be initialized");

    auto collectRules = [this](const AStylesheet& sh) {
        for (const auto& r : sh.getRules()) {
            if (r.getSelector().isPossiblyApplicable(this)) {
                mAssHelper->mPossiblyApplicableRules << r;
                r.getSelector().setupConnections(this, mAssHelper);
            }
        }
    };

    collectRules(AStylesheet::global());

    walkToParentStack(this, [&](AView* v) {
        if (!v->mExtraStylesheet) {
            return;
        }
        collectRules(*v->mExtraStylesheet);
    });

    invalidateStateStylesImpl();
}

void AView::invalidateStateStylesImpl() {
    if (!mAssHelper)
        return;
    const auto layoutRelevantStyle = [&] { return std::tuple(mMargin, mMinSize, mMaxSize); };
    const auto before = layoutRelevantStyle();
    // what is drawn with the old styles has to be redrawn too, i.e., the place a transformed view moves from
    redraw();
    mCursor.reset();
    mOverflow = AOverflow::VISIBLE;
    mMargin = {};
    mMinSize = {};
    mBorderRadius = 0.f;
    // mForceStencilForBackground = false;
    mMaxSize = { -1, -1 };
    mOpacity = 1;
    mTextColor = AColor::BLACK;
    aui::zero(mAss);
    mAssHelper->state.backgroundCropping.size.reset();
    mAssHelper->state.backgroundCropping.offset.reset();
    mAssHelper->state.backgroundImage.reset();
    mAssHelper->state.backgroundUrl.dpiMargin.reset();
    mAssHelper->state.backgroundUrl.overlayColor.reset();
    mAssHelper->state.backgroundUrl.rep.reset();
    mAssHelper->state.backgroundUrl.scale.reset();
    mAssHelper->state.backgroundUrl.sizing.reset();
    mAssHelper->state.backgroundUrl.image.reset();

    mApplyingStyles = true;
    AUI_DEFER { mApplyingStyles = false; };

    for (const auto& r : mAssHelper->mPossiblyApplicableRules) {
        if (r.getSelector().isStateApplicable(this)) {
            applyAssRule(r);
        }
    }
    applyAssRule(mCustomStyleRule);
    if (mExplicitMinSize) {
        mMinSize = *mExplicitMinSize;
    }
    commitStyle();

    if (before != layoutRelevantStyle()) {
        mLayoutContributionChanged = true;
    }
    requestLayout();
    redraw();
}

bool AView::hasFocus() const { return mHasFocus; }

AMinMaxAxis AView::computeMinMaxAxis(int height) {
    ensureAssUpdated();
    if (auto cached = mMinMaxSizesCache.get(height)) {
        return *cached;
    }

    auto sizes = onComputeIntrinsicMinMaxAxis(height == -1 ? -1 : std::max(0, height - mPadding.vertical()));
    sizes.min += mPadding.horizontal();
    sizes.max += mPadding.horizontal();

    if (mFixedSize.x != 0) {
        sizes.min = sizes.max = mFixedSize.x;
    } else {
        sizes.min = std::max(sizes.min, mMinSize.x);
        sizes.max = std::max(sizes.max, sizes.min);
        if (mMaxSize.x != -1) {
            sizes.max = std::min(sizes.max, mMaxSize.x);
            sizes.min = std::min(sizes.min, sizes.max);
        }
    }

    return mMinMaxSizesCache.put(height, sizes);
}

glm::ivec2 AView::measure(AConstraints constraints) {
    ensureAssUpdated();

    if (mFixedSize.x != 0 && mFixedSize.y != 0) {
        return mFixedSize;
    }

    if (auto cached = mMeasureCache.get(constraints)) {
        return *cached;
    }

    AConstraints effective = constraints;
    const bool requestedUnlimitedInline = effective.maxInline == -1;
    const bool requestedUnlimitedBlock = effective.maxBlock == -1;
    bool unlimitedInline = requestedUnlimitedInline;
    bool unlimitedBlock = requestedUnlimitedBlock;

    if (mFixedSize.x != 0) {
        effective.minInline = effective.maxInline = mFixedSize.x;
        unlimitedInline = false;
    } else {
        if (mMaxSize.x != -1) {
            effective.maxInline = unlimitedInline ? mMaxSize.x : std::min(effective.maxInline, mMaxSize.x);
            // our parent may stretch us (i.e. expanding in AStackedLayout), but never past our max size.
            effective.minInline = std::min(effective.minInline, mMaxSize.x);
            unlimitedInline = false;
        }
        // our own min size wins over our max size, though.
        effective.minInline = std::max(effective.minInline, mMinSize.x);
    }
    if (mFixedSize.y != 0) {
        effective.minBlock = effective.maxBlock = mFixedSize.y;
        unlimitedBlock = false;
    } else {
        if (mMaxSize.y != -1) {
            effective.maxBlock = unlimitedBlock ? mMaxSize.y : std::min(effective.maxBlock, mMaxSize.y);
            effective.minBlock = std::min(effective.minBlock, mMaxSize.y);
            unlimitedBlock = false;
        }
        effective.minBlock = std::max(effective.minBlock, mMinSize.y);
    }

    const int effectiveMaxInline =
        unlimitedInline ? std::numeric_limits<int>::max() : std::max(effective.minInline, effective.maxInline);
    const int effectiveMaxBlock =
        unlimitedBlock ? std::numeric_limits<int>::max() : std::max(effective.minBlock, effective.maxBlock);

    int hPadding = mPadding.left + mPadding.right;
    int vPadding = mPadding.top + mPadding.bottom;

    AConstraints content;
    content.minInline = std::max(0, effective.minInline - hPadding);
    content.maxInline = unlimitedInline ? -1 : std::max(0, effectiveMaxInline - hPadding);
    content.minBlock = std::max(0, effective.minBlock - vPadding);
    content.maxBlock = unlimitedBlock ? -1 : std::max(0, effectiveMaxBlock - vPadding);

    glm::ivec2 content_size = onIntrinsicMeasure(content);

    glm::ivec2 measured;
    measured.x = std::max(content_size.x + hPadding, effective.minInline);
    measured.y = std::max(content_size.y + vPadding, effective.minBlock);
    if (mFixedSize.x != 0) {
        measured.x = mFixedSize.x;   // contents that do not fit overflow instead of growing us.
    } else if (mMaxSize.x != -1) {
        measured.x = std::min(measured.x, effectiveMaxInline);
    }
    if (mFixedSize.y != 0) {
        measured.y = mFixedSize.y;
    } else if (mMaxSize.y != -1) {
        measured.y = std::min(measured.y, effectiveMaxBlock);
    }

    return mMeasureCache.put(constraints, measured);
}

glm::ivec2 AView::onIntrinsicMeasure(AConstraints constraints) {
    const auto minMax = onComputeIntrinsicMinMaxAxis(constraints.isUnlimitedBlock() ? -1 : constraints.maxBlock);
    const int maxInline = constraints.isUnlimitedInline() ? std::numeric_limits<int>::max() : constraints.maxInline;
    return {
        std::clamp(minMax.max, constraints.minInline, maxInline),
        constraints.minBlock,
    };
}

AMinMaxAxis AView::onComputeIntrinsicMinMaxAxis(int height) { return {}; }

void AView::getTransform(glm::mat4& transform) const {
    transform = glm::translate(transform, glm::vec3 { getPosition(), 0.f });
}

void AView::pack() { layout(getPosition(), measure(AConstraints {})); }

void AView::addAssName(const AString& assName) {
    AUI_ASSERTX(!assName.empty(), "empty ass name");
    if (mAssNames.contains(assName)) {
        return;
    }
    mAssNames << assName;
    invalidateAssHelper();
}

void AView::invalidateAssHelper() {
    redraw();
    mAssHelper = nullptr;
    aui::zero(mAss);
    redraw();
}

void AView::removeAssName(const AString& assName) {
    AUI_ASSERTX(!assName.empty(), "empty ass name");
    mAssNames.removeAll(assName);
    invalidateAssHelper();
}

namespace {
void setupConnectionsCustomStyleRecursive(AView* view, const ass::PropertyListRecursive& propertyList) {
    for (const auto& d : propertyList.conditionalPropertyLists()) {
        d.selector.setupConnections(view, view->getAssHelper());
        setupConnectionsCustomStyleRecursive(view, d.list);
    }
}
}   // namespace

void AView::ensureAssUpdated() {
    if (mAssHelper == nullptr) {
        mAssHelper = _new<AAssHelper>();

        setupConnectionsCustomStyleRecursive(this, mCustomStyleRule);

        connect(customCssPropertyChanged, mAssHelper, &AAssHelper::onInvalidateStateAss);
        connect(mAssHelper->invalidateFullAss, this, [&]() { mAssHelper = nullptr; });
        connect(mAssHelper->invalidateStateAss, me::invalidateStateStyles);

        invalidateAllStyles();
    }
}

void AView::onMouseEnter() {
    mMouseEntered = true;
    if (ASurface::current()->shouldDisplayHoverAnimations()) {
        mHovered.set(this, true);
    }
}

void AView::onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) {
    if (mCursor) {
        AUI_NULLSAFE(ASurface::current())->setCursor(mCursor);
    }
}

void AView::onMouseLeave() {
    mMouseEntered = false;
    mHovered.set(this, false);
}

void AView::onPointerPressed(const APointerPressedEvent& event) {
    if (!mPressed.contains(event.pointerIndex)) {
        mPressed << event.pointerIndex;
        emit pressedState(true, event.pointerIndex);
        emit pressed(event.pointerIndex);
    }
}

void AView::onPointerReleased(const APointerReleasedEvent& event) {
    mPressed.removeAll(event.pointerIndex);
    try {
        emit pressedState(false, event.pointerIndex);
        emit released(event.pointerIndex);

        if (event.triggerClick) {
            emit clickedButton(event.pointerIndex);
            if (event.asButton == AInput::LBUTTON) {
                emit clicked();
            }
            switch (event.pointerIndex.rawValue()) {
                case AInput::RBUTTON:
                    emit clickedRight;
                    emit clickedRightOrLongPressed;

                    auto menuModel = composeContextMenu();
                    if (!menuModel.empty()) {
                        AMenu::show(menuModel);
                    }

                    break;
            }
        }
    } catch (const AException& e) {
        aui::logger().err(LOG_TAG) << "Unhandled exception in clicked signal: " << e;
    } catch (const std::exception& e) {
        aui::logger().err(LOG_TAG) << "Unhandled exception in clicked signal: " << e;
    }
}

AMenuModel AView::composeContextMenu() { return {}; }

void AView::onPointerDoubleClicked(const APointerPressedEvent& event) { emit doubleClicked(event.pointerIndex); }

void AView::onScroll(const AScrollEvent& event) { emit scrolled(event.delta); }

void AView::onKeyDown(AInput::Key key) { emit keyPressed(key); }

void AView::onKeyRepeat(AInput::Key key) {}

void AView::onKeyUp(AInput::Key key) { emit keyReleased(key); }

void AView::onFocusAcquired() { mHasFocus.set(this, true); }

void AView::onFocusLost() { mHasFocus.set(this, false); }

void AView::onCharEntered(AChar c) {}

bool AView::handlesNonMouseNavigation() { return false; }

void AView::setEnabled(bool enabled) {
    mDirectlyEnabled = enabled;
    updateEnableState();
}
void AView::updateEnableState() {
    if (!mEnabled) {
        onMouseLeave();
    }

    bool newEnabled = mDirectlyEnabled && mParentEnabled;
    if (mEnabled == newEnabled) {
        return;
    }

    mEnabled = newEnabled;
    emit mEnabledChanged(newEnabled);
    emit customCssPropertyChanged;
    setSignalsEnabled(mEnabled);
    emit customCssPropertyChanged();
    redraw();
}

void AView::setAnimator(const _<AAnimator>& animator) {
    mAnimator = animator;
    if (mAnimator)
        mAnimator->setView(this);
}

glm::ivec2 AView::getPositionInWindow() const {
    glm::ivec2 p(0);
    for (const AView* i = this; i && i->getParent(); i = i->getParent()) {
        p += i->getPosition();
    }
    return p;
}

void AView::setPosition(glm::ivec2 position) {
    if (mPosition == position) [[unlikely]] {
        return;
    }
    // the window redraws only what is invalidated: the pixels at the old position, too
    redraw();
    mPosition = position;
    redraw();
    emit mPositionChanged(position);
}

void AView::setSize(glm::ivec2 size) {
    auto newSize = mSize;
    // our container decides how much space we get: if it has less than our min size, we are squeezed, not overflowing.
    // a fixed size is the only exception — it is law.
    newSize.x = mFixedSize.x != 0 ? mFixedSize.x : size.x;
    newSize.y = mFixedSize.y != 0 ? mFixedSize.y : size.y;
    if (mMaxSize.x != -1) {
        newSize.x = glm::min(newSize.x, mMaxSize.x);
    }
    if (mMaxSize.y != -1) {
        newSize.y = glm::min(newSize.y, mMaxSize.y);
    }

    if (mSize == newSize) [[unlikely]] {
        return;
    }
    // the pixels outside of the new size, if it shrinks
    redraw();
    mSize = newSize;
    redraw();
    emit mSizeChanged(newSize);
}

void AView::layout(int x, int y, int w, int h) {
    if (mPosition == glm::ivec2(x, y) && mLastLayoutSize == glm::ivec2(w, h) && !mWantsLayoutUpdate) {
        return;
    }
    auto oldPosition = mPosition;
    auto oldSize = mSize;
    setPosition({ x, y });
    setSize({ w, h });
    {
        std::unique_lock lock(mLayoutGuard, std::try_to_lock);
        AUI_ASSERTX(lock.owns_lock(), "unable to lock layout of itself? recursive lock?");
        onLayout(mSize);
    }
    mSkipUntilLayoutUpdate = false;
    mWantsLayoutUpdate = false;
    mPendingLayoutRoot = false;
    mLastLayoutSize = mSize;
    if (oldPosition != mPosition || oldSize != mSize) {
        emit geometryChanged(mPosition, mSize);
    }
}

void AView::onLayout(glm::ivec2 size) {}

bool AView::consumesClick(const glm::ivec2& pos) {
    if (mSkipUntilLayoutUpdate) {
        return false;
    }
    return true;
}

void AView::notifyParentChildFocused(const _<AView>& view) {
    if (mParent == nullptr)
        return;

    emit mParent->childFocused(view);
    mParent->notifyParentChildFocused(view);
}

void AView::focus(bool needFocusChainUpdate) {
    // holding reference here
    auto mySharedPtr = aui::ptr::shared_from_this(this);

    notifyParentChildFocused(mySharedPtr);

    AThread::main()->enqueue([mySharedPtr = std::move(mySharedPtr), needFocusChainUpdate]() {
        auto window = mySharedPtr->getWindow();
        if (!window) {
            return;
        }
        window->setFocusedView(mySharedPtr);
        if (needFocusChainUpdate) {
            window->updateFocusChain();
        }
    });
}

bool AView::capturesFocus() { return true; }

Visibility AView::getVisibilityRecursive() const {
    if (mVisibility == Visibility::GONE)
        return Visibility::GONE;

    int v = int(mVisibility);

    for (auto target = mParent; target; target = target->mParent) {
        if (v < int(target->mVisibility)) {
            v = int(target->mVisibility);
            if (v == int(Visibility::GONE)) {
                return Visibility::GONE;
            }
        }
    }

    return static_cast<Visibility>(v);
}

void AView::onDpiChanged() { mAssHelper = nullptr; }

void AView::notifyParentEnabledStateChanged(bool enabled) {
    mParentEnabled = enabled;
    updateEnableState();
}

bool AView::onGesture(const glm::ivec2& origin, const AGestureEvent& event) {
    return transformGestureEventsToDesktop(origin, event);
}
bool AView::transformGestureEventsToDesktop(const glm::ivec2& origin, const AGestureEvent& event) {
    return std::visit(
        aui::lambda_overloaded {
            [&](const ALongPressEvent& e) {
                auto menuModel = composeContextMenu();
                bool result = false;
                if (clickedRightOrLongPressed) {
                    emit clickedRightOrLongPressed;
                    result = true;
                }
                if (!menuModel.empty()) {
                    AMenu::show(menuModel);
                    result = true;
                }
                return result;
            },
            [&](const auto& e) { return false; } },
        event);
}

void AView::applyAssRule(const ass::PropertyList& propertyList) {
    for (const auto& d : propertyList.declarations()) {
        auto slot = d->getPropertySlot();
        if (slot != ass::prop::PropertySlot::NONE) {
            mAss[int(slot)] = d->isNone() ? nullptr : d.get();
        }
        d->applyFor(this);
    }
}

void AView::applyAssRule(const ass::PropertyListRecursive& propertyList) {
    applyAssRule(static_cast<const ass::PropertyList&>(propertyList));

    for (const auto& d : propertyList.conditionalPropertyLists()) {
        if (d.selector.isStateApplicable(this)) {
            applyAssRule(d.list);
        }
    }
}

ALayoutDirection AView::parentLayoutDirection() const noexcept {
    if (mParent == nullptr)
        return ALayoutDirection::NONE;
    if (mParent->getLayout() == nullptr)
        return ALayoutDirection::NONE;
    return mParent->getLayout()->getLayoutDirection();
}

void AView::setCustomStyle(ass::PropertyListRecursive rule) {
    AUI_ASSERT_UI_THREAD_ONLY();
    // mAss points to the properties of the old rule, and the restyle reads them to redraw where the view was shown:
    // they live until then
    const auto oldRule = std::exchange(mCustomStyleRule, std::move(rule));
    if (mAssHelper == nullptr) {
        // no restyle until the next ensureAssUpdated, which reads mAss too
        redraw();
        aui::zero(mAss);
        return;
    }
    AUI_ASSERTX(mAssHelper != nullptr, "invalidateAllStyles requires mAssHelper to be initialized");
    invalidateStateStylesImpl();
}

bool AView::hasIndirectParent(const _<AView>& v) {
    for (auto p = getParent(); p != nullptr; p = p->getParent()) {
        if (p == v.get()) {
            return true;
        }
    }
    return false;
}

bool AView::wantsTouchscreenKeyboard() { return false; }

void AView::setExtraStylesheet(AStylesheet&& extraStylesheet) {
    mExtraStylesheet = _new<AStylesheet>(std::move(extraStylesheet));
    invalidateAssHelper();
}

void AView::onClickPrevented() {
    auto pressed = std::move(mPressed);
    for (auto v : pressed) {
        emit pressedState(false, v);
        emit released(v);
    }
}

void AView::setCursor(AOptional<ACursor> cursor) {
    mCursor = std::move(cursor);
    if (mParent) {   // ASurface does not have parent
        ASurface::current()->forceUpdateCursor();
    }
}

void AView::onViewGraphSubtreeChanged() {
    invalidateAssHelper();
    emit viewGraphSubtreeChanged;
}

void AView::setVisibility(Visibility visibility) noexcept {
    if (mVisibility == visibility) {
        return;
    }
    if ((mVisibility & Visibility::FLAG_RENDER_NEEDED) && !(visibility & Visibility::FLAG_RENDER_NEEDED)) {
        // while the view is still drawn: markPixelDataInvalid ignores views that are not, and the pixels it leaves
        // would stay on screen
        redraw();
    }
    auto prev = std::exchange(mVisibility, visibility);
    if ((mVisibility & Visibility::FLAG_CONSUME_SPACE) != (prev & Visibility::FLAG_CONSUME_SPACE)) {
        markLayoutContributionChanged();
    }
    redraw();
    emit mVisibilityChanged(visibility);
}

namespace aui::view::impl {
bool isDefinitelyInvisible(AView& view);
ARect<int> transformedBounds(const glm::mat4& transform, const ARect<int>& rect);
}

void AView::markPixelDataInvalid(ARect<int> invalidArea) {
    if (!(mVisibility & Visibility::FLAG_RENDER_NEEDED)) {
        // not drawn (i.e., a hidden page of APageView): nothing changes on screen
        return;
    }

    if (getOverflow() != AOverflow::VISIBLE) {
        // clip by overflow
        invalidArea.p1 = glm::max(invalidArea.p1, glm::ivec2(0));
        invalidArea.p2 = glm::min(invalidArea.p2, getSize());
    }

    if (const auto transform = getStyleTransform(); transform != glm::mat4(1.f)) {
        invalidArea = aui::view::impl::transformedBounds(transform, invalidArea);
    }

    AUI_NULLSAFE(mParent)->markPixelDataInvalid(invalidArea.translate(getPosition()));
}

AString AView::debugString() const {
    return "{} at {}"_format(mAssNames.empty() ? IStringable::toString(this) : mAssNames.last(), getPositionInWindow());
}

IInspectable::DebugInspectorInfo AView::debugInspectorInfo() {
    DebugInspectorInfo info;
    info.reserve(11);
    info.push_back({ "Position", mPosition });
    info.push_back({ "Size", mSize });
    info.push_back({ "Min size", mMinSize });
    info.push_back({ "Max size", mMaxSize });
    info.push_back({ "Fixed size", mFixedSize });
    info.push_back({ "Expanding", mExpanding });
    info.push_back({ "Visibility", "{}"_format(mVisibility) });
    info.push_back({ "Enabled", mEnabled });
    info.push_back({ "Text color", mTextColor });
    info.push_back({ "Opacity", float(mOpacity) });
    info.push_back({ "Border radius", mBorderRadius });
    return info;
}

void AView::forceUpdateLayoutRecursively() {
    AUI_DO_ONCE {
        aui::logger().warn(LOG_TAG)
            << "AView::forceUpdateLayoutRecursively() called; it's for debugging purposes only.";
    }
    requestLayout();
}

void AView::commitStyle() {}

std::ostream& operator<<(std::ostream& os, const AView& view) {
    os << view.debugString();
    return os;
}
