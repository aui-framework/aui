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

//
// Created by alex2 on 06.12.2020.
//

#include <AUI/Util/ARaiiHelper.h>
#include <AUI/View/AScrollArea.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/ASS/ASS.h>
#include <AUI/ASS/Property/ImagePaint.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ALabel.h>
#include <AUI/View/AAbstractTextField.h>
#include <limits>
#include "AScrollbar.h"
#include "ASpacerExpanding.h"
#include <algorithm>

using namespace std::chrono_literals;

const _<ATimer>& AScrollbar::buttonTimer() {
    static _<ATimer> timer = _new<ATimer>(100ms);
    return timer;
}

namespace {
using namespace ass;

Modifier scrollButton(AView& button, AString icon, FixedSize size) {
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    return Visibility::GONE;
#else
    AObject::connect(button.hoveredState, &button, &AView::redraw);
    auto modifier = Modifier {} | size;
    modifier.renderBehind([drawable = IDrawable::fromUrl(icon)](Modifier::RenderCtx ctx) {
        const bool enabled = *ctx.view->enabled();
        if (enabled && ctx.view->isMouseHover()) {
            SolidFill { 0xc0c0c0_rgb }.draw(ctx);
        }
        if (drawable) {
            ass::detail::drawImage(ctx.render, *drawable, {
                .bounds = ctx.size,
                .overlayColor = enabled ? 0x404040_rgb : 0x707070_rgb,
            });
        }
    });
    return modifier;
#endif
}

Modifier scrollHandle(AView& handle) {
    AObject::connect(handle.hoveredState, &handle, &AView::redraw);
    auto style = Modifier {} | Margin { 1_px } | MinSize { 15_dp };
#if AUI_PLATFORM_IOS || AUI_PLATFORM_ANDROID
    style = std::move(style) | FixedSize { 6_dp, {} };
    const auto shape = AShapeRoundedRectangle { 3_dp };
#else
    constexpr auto shape = AShapeRectangle {};
#endif
    style.renderBackground([shape](Modifier::RenderCtx ctx) {
        SolidFill { ctx.view->isMouseHover() ? 0xc0c0c0_rgb : 0xcccccc_rgb, shape }.draw(ctx);
    });
    return style;
}
}   // namespace

AScrollbar::AScrollbar(ALayoutDirection direction) : mDirection(direction) {
    mForwardButton = _new<AScrollbarButton>(*this);
    mBackwardButton = _new<AScrollbarButton>(*this);

    connect(mForwardButton->pressed, me::scrollForward);
    connect(mBackwardButton->pressed, me::scrollBackward);

    switch (direction) {
        case ALayoutDirection::HORIZONTAL:
            setLayout(std::make_unique<AHorizontalLayout>());

            mForwardButton->setModifier(scrollButton(*mForwardButton, ":uni/svg/sb-right.svg", { 17_dp, 15_dp }));
            mBackwardButton->setModifier(scrollButton(*mBackwardButton, ":uni/svg/sb-left.svg", { 17_dp, 15_dp }));
            break;
        case ALayoutDirection::VERTICAL:
            setLayout(std::make_unique<AVerticalLayout>());
            mForwardButton->setModifier(scrollButton(*mForwardButton, ":uni/svg/sb-down.svg", { 15_dp, 17_dp }));
            mBackwardButton->setModifier(scrollButton(*mBackwardButton, ":uni/svg/sb-up.svg", { 15_dp, 17_dp }));
            break;
        case ALayoutDirection::NONE:
            break;
    }
    mHandle = aui::ptr::manage_shared(new AScrollbarHandle(*this));

    mHandle->setModifier(scrollHandle(*mHandle));
    connect(enabled().changed, this, [this](bool enabled) {
        mHandle->setVisibility(enabled && getMaxScroll() > 0 ? Visibility::VISIBLE : Visibility::GONE);
    });
    setModifier(ass::Margin { 0_px, 0_px, 0_px, 2_px });
    addView(mBackwardButton);
    addView(mOffsetSpacer = _new<AScrollbarOffsetSpacer>());
    addView(mHandle);
    addView(_new<ASpacerExpanding>());
    addView(mForwardButton);

    setScroll(0);
}

void AScrollbar::setOffset(size_t o) {
    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            mOffsetSpacer->setSize({ o, 0 });
            break;
        case ALayoutDirection::VERTICAL:
            mOffsetSpacer->setSize({ 0, o });
            break;
        case ALayoutDirection::NONE:
            break;
    }
}

void AScrollbar::setScrollDimensions(size_t viewportSize, size_t fullSize) {
    if (std::tie(mViewportSize, mFullSize) == std::tie(viewportSize, fullSize)) {
        return;
    }
    mViewportSize = viewportSize;
    mFullSize = fullSize;

    bool isOverflowing = mViewportSize < mFullSize;
    if (isOverflowing) {
        enable();
    }

    updateScrollHandleSize();
    bool shouldScrollToEnd = mStickToEnd && mStickToEnd->locked;
    setScroll(mCurrentScroll);   // validates mCurrentScroll since mViewportSize and mFullSize are updated

    if (shouldScrollToEnd) {
        scrollToEnd();
    }
    emit updatedMaxScroll(getMaxScroll());

    if (!isOverflowing) {
        disable();
    }
}

void AScrollbar::updateScrollHandleSize() {
    using namespace ass;

    if (mAppearance == ScrollbarAppearance::NEVER) {
        setVisibility(Visibility::GONE);
        return;
    }

    if (mViewportSize >= mFullSize) {
        switch (mAppearance) {
            case ScrollbarAppearance::ALWAYS:
                setVisibility(Visibility::VISIBLE);
                mHandle->setVisibility(Visibility::GONE);
                break;
            case ScrollbarAppearance::ON_DEMAND:
                setVisibility(Visibility::GONE);
                break;
            case ScrollbarAppearance::NEVER:
                break;
        }
        return;
    }

    int scrollbarSpace = 0;
    const auto backwardButtonOccupiedSpace = getMeasuredButtonOccupiedSpace(mBackwardButton);
    const auto forwardButtonOccupiedSpace = getMeasuredButtonOccupiedSpace(mForwardButton);

    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            scrollbarSpace = getWidth() - (backwardButtonOccupiedSpace + forwardButtonOccupiedSpace);
            break;
        case ALayoutDirection::VERTICAL:
            scrollbarSpace = getHeight() - (backwardButtonOccupiedSpace + forwardButtonOccupiedSpace);
            break;
        case ALayoutDirection::NONE:
            break;
    }
    scrollbarSpace = glm::max(scrollbarSpace, 0);

    auto handleSize = mFullSize > 0 ? int(scrollbarSpace * mViewportSize / mFullSize) : 0;

    setVisibility(Visibility::VISIBLE);
    mHandle->setVisibility(*enabled() ? Visibility::VISIBLE : Visibility::GONE);
    mHandle->setOverridenSize(handleSize);
    updateScrollHandleOffset(getMaxScroll());
}

void AScrollbar::setScroll(int scroll) {
    int max = getMaxScroll();
    auto newScroll = glm::clamp(scroll, 0, max);
    if (mCurrentScroll != newScroll) {
        mCurrentScroll = newScroll;

        updateScrollHandleOffset(max);

        emit scrolled(mCurrentScroll);
    }
    const bool scrolledToEnd = newScroll == max;
    if (mStickToEnd) {
        mStickToEnd->locked = scrolledToEnd;
    }
}

void AScrollbar::updateScrollHandleOffset(int max) {
    float availableSpace = getAvailableSpaceForSpacer();

    int handlePos = max > 0 ? float(mCurrentScroll) / max * availableSpace : 0;

    handlePos = glm::max(handlePos, 0);

    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            mOffsetSpacer->setFixedSize(glm::ivec2 { handlePos, 0 });
            break;
        case ALayoutDirection::VERTICAL:
            mOffsetSpacer->setFixedSize(glm::ivec2 { 0, handlePos });
            break;
        case ALayoutDirection::NONE:
            break;
    }
    requestLayout();
    redraw();
}

void AScrollbar::onScroll(float& delta) {
    // scroll 3 lines of text
    emit this->triggeredManually;
    auto prevScroll = this->getCurrentScroll();
    this->setScroll(mCurrentScroll + delta);
    auto newDelta = getCurrentScroll() - prevScroll;
    delta -= float(newDelta);
}

static int getButtonScrollSpeed() noexcept {
    if (AInput::isKeyDown(AInput::LSHIFT))
        return 100;

    if (AInput::isKeyDown(AInput::LCONTROL))
        return 1;

    return 10;
}

void AScrollbar::scrollForward() {
    setScroll(mCurrentScroll + getButtonScrollSpeed());
    buttonTimer()->start();
    connect(buttonTimer()->fired, this, [&] {
        if (AInput::isKeyDown(AInput::LBUTTON)) {
            setScroll(mCurrentScroll + getButtonScrollSpeed());
        } else {
            buttonTimer()->stop();
            AObject::disconnect();
        }
    });

    emit triggeredManually;
}

void AScrollbar::scrollBackward() {
    setScroll(mCurrentScroll - getButtonScrollSpeed());
    buttonTimer()->start();
    connect(buttonTimer()->fired, this, [&] {
        if (AInput::isKeyDown(AInput::LBUTTON)) {
            setScroll(mCurrentScroll - getButtonScrollSpeed());
        } else {
            buttonTimer()->stop();
            AObject::disconnect();
        }
    });

    emit triggeredManually;
}

void AScrollbar::onPointerPressed(const APointerPressedEvent& event) { AViewContainerBase::onPointerPressed(event); }

void AScrollbar::handleScrollbar(float delta, int baseScroll) {
    auto availableSpace = getAvailableSpaceForSpacer();
    if (availableSpace <= 0.f) {
        return;
    }
    setScroll(baseScroll + delta * float(getMaxScroll()) / availableSpace);
}

int AScrollbar::getMeasuredButtonOccupiedSpace(const _<AView>& view) const {
    // visibility must be accounted for: a GONE button occupies no space (see ALayout "Visibility and space
    // consumption").
    if (!(view->getVisibility() & Visibility::FLAG_CONSUME_SPACE)) {
        return 0;
    }
    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL: {
            const auto measured = view->measure(AConstraints::fixedBlock(getHeight()));
            return measured.x + view->getMargin().horizontal();
        }

        case ALayoutDirection::VERTICAL: {
            const auto measured = view->measure(AConstraints::fixedInline(getWidth()));
            return measured.y + view->getMargin().vertical();
        }

        case ALayoutDirection::NONE:
            break;
    }
    return 0;
}

int AScrollbar::getMeasuredHandleOccupiedSpace() const {
    // visibility must be accounted for: a GONE handle occupies no space (see ALayout "Visibility and space
    // consumption").
    if (!(mHandle->getVisibility() & Visibility::FLAG_CONSUME_SPACE)) {
        return 0;
    }
    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL: {
            const auto measured = mHandle->measure(AConstraints::fixedBlock(getHeight()));
            return measured.x + mHandle->getMargin().horizontal();
        }

        case ALayoutDirection::VERTICAL: {
            const auto measured = mHandle->measure(AConstraints::fixedInline(getWidth()));
            return measured.y + mHandle->getMargin().vertical();
        }

        case ALayoutDirection::NONE:
            break;
    }
    return 0;
}

// IMPORTANT: visibility MUST be taken into account here. Views that don't have Visibility::FLAG_CONSUME_SPACE (i.e.
// Visibility::GONE, like the scrollbar buttons on mobile or the handle when there's nothing to scroll) must not
// contribute to the scrollbar's size; otherwise a hidden button with FixedSize(15_dp) makes the whole scrollbar thick.
static glm::ivec2 measureConsumingSpace(const _<AView>& view) {
    if (!(view->getVisibility() & Visibility::FLAG_CONSUME_SPACE)) {
        return { 0, 0 };
    }
    return view->measure(AConstraints {});
}

int AScrollbar::chromeThickness() const {
    // see measureConsumingSpace: visibility must be accounted for.
    const auto backward = measureConsumingSpace(mBackwardButton);
    const auto forward = measureConsumingSpace(mForwardButton);
    const auto handle = measureConsumingSpace(mHandle);
    const auto handleMargin =
        !!(mHandle->getVisibility() & Visibility::FLAG_CONSUME_SPACE) ? mHandle->getMargin() : ABoxFields {};

    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            return std::max({ backward.y, forward.y, handle.y + handleMargin.vertical() });

        case ALayoutDirection::VERTICAL:
            return std::max({ backward.x, forward.x, handle.x + handleMargin.horizontal() });

        case ALayoutDirection::NONE:
            break;
    }
    return 0;
}

int AScrollbar::minimumChromeLength() const {
    // see measureConsumingSpace: visibility must be accounted for.
    const auto backward = measureConsumingSpace(mBackwardButton);
    const auto forward = measureConsumingSpace(mForwardButton);
    const auto handle = measureConsumingSpace(mHandle);
    const auto handleMargin =
        !!(mHandle->getVisibility() & Visibility::FLAG_CONSUME_SPACE) ? mHandle->getMargin() : ABoxFields {};

    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            return backward.x + forward.x + handle.x + handleMargin.horizontal();

        case ALayoutDirection::VERTICAL:
            return backward.y + forward.y + handle.y + handleMargin.vertical();

        case ALayoutDirection::NONE:
            break;
    }
    return 0;
}

glm::ivec2 AScrollbar::onIntrinsicMeasure(AConstraints constraints) {
    const int thickness = chromeThickness();
    const int minimumLength = minimumChromeLength();

    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL: {
            const int width =
                constraints.isUnlimitedInline()
                    ? std::max(minimumLength, constraints.minInline)
                    : std::clamp(minimumLength, constraints.minInline, constraints.maxInline);
            return { width, thickness };
        }

        case ALayoutDirection::VERTICAL: {
            const int height =
                constraints.isUnlimitedBlock()
                    ? std::max(minimumLength, constraints.minBlock)
                    : std::clamp(minimumLength, constraints.minBlock, constraints.maxBlock);
            return { thickness, height };
        }

        case ALayoutDirection::NONE:
            break;
    }
    return {};
}

AMinMaxAxis AScrollbar::onComputeIntrinsicMinMaxAxis(int) {
    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            return {
                .min = minimumChromeLength(),
                .max = minimumChromeLength(),
            };

        case ALayoutDirection::VERTICAL:
            return {
                .min = chromeThickness(),
                .max = chromeThickness(),
            };

        case ALayoutDirection::NONE:
            break;
    }
    return {};
}

float AScrollbar::getAvailableSpaceForSpacer() {
    const auto backwardButtonOccupiedSpace = getMeasuredButtonOccupiedSpace(mBackwardButton);
    const auto forwardButtonOccupiedSpace = getMeasuredButtonOccupiedSpace(mForwardButton);
    const auto handleOccupiedSpace = getMeasuredHandleOccupiedSpace();

    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            return glm::max(
                0, getWidth() - (backwardButtonOccupiedSpace + forwardButtonOccupiedSpace + handleOccupiedSpace));

        case ALayoutDirection::VERTICAL:
            return glm::max(
                0, getHeight() - (backwardButtonOccupiedSpace + forwardButtonOccupiedSpace + handleOccupiedSpace));

        case ALayoutDirection::NONE:
            break;
    }
    return 0;
}

void AScrollbar::squeezeIntoCrossAxis(AView& child) const noexcept {
    auto size = child.getSize();
    const auto margin = child.getMargin();
    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            size.y = glm::min(size.y, glm::max(0, getHeight() - margin.vertical()));
            break;

        case ALayoutDirection::VERTICAL:
            size.x = glm::min(size.x, glm::max(0, getWidth() - margin.horizontal()));
            break;

        case ALayoutDirection::NONE:
            return;
    }
    if (size == child.getSize()) {
        return;
    }
    child.setSizeForced(size);   // see declaration: our cross axis wins over the child's ass::FixedSize.
}

void AScrollbarButton::onLayout(glm::ivec2 size) {
    const auto margins = getMargin().occupiedSize();
    switch (mScrollbar.mDirection) {
        case ALayoutDirection::HORIZONTAL:
            size.y = glm::max(0, mScrollbar.getHeight() - margins.y);
            break;

        case ALayoutDirection::VERTICAL:
            size.x = glm::max(0, mScrollbar.getWidth() - margins.x);
            break;

        case ALayoutDirection::NONE:
            break;
    }

    AView::setSize(size);
    mScrollbar.squeezeIntoCrossAxis(*this);
    AView::onLayout(getSize());
}

void AScrollbarHandle::onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) {
    AView::onPointerMove(pos, event);
    if (mDragging) {
        auto currentMousePos = glm::vec2(getPositionInWindow()) + pos;
        auto delta = currentMousePos - mInitialMousePos;
        switch (mScrollbar.mDirection) {
            case ALayoutDirection::HORIZONTAL:
                mScrollbar.handleScrollbar(delta.x, mInitialScroll);
                break;
            case ALayoutDirection::VERTICAL:
                mScrollbar.handleScrollbar(delta.y, mInitialScroll);
                break;
            case ALayoutDirection::NONE:
                break;
        }
    }
}

void AScrollbarHandle::onPointerPressed(const APointerPressedEvent& event) {
    AView::onPointerPressed(event);
    mInitialMousePos = glm::vec2(getPositionInWindow()) + event.position;
    mInitialScroll = mScrollbar.mCurrentScroll;

    mDragging = true;
    emit mScrollbar.triggeredManually;
}

void AScrollbarHandle::onPointerReleased(const APointerReleasedEvent& event) {
    AView::onPointerReleased(event);
    mDragging = false;
}

AMinMaxAxis AScrollbarHandle::onComputeIntrinsicMinMaxAxis(int height) {
    switch (mScrollbar.mDirection) {
        case ALayoutDirection::VERTICAL:
            return { .min = static_cast<int>((15_dp).getValuePx()), .max = static_cast<int>((15_dp).getValuePx()) };

        case ALayoutDirection::HORIZONTAL:
            return { .min = mOverridenSize, .max = mOverridenSize };

        case ALayoutDirection::NONE:
            break;
    }
    return {};
}

glm::ivec2 AScrollbarHandle::onIntrinsicMeasure(AConstraints constraints) {
    switch (mScrollbar.mDirection) {
        case ALayoutDirection::VERTICAL:
            return { static_cast<int>((15_dp).getValuePx()), mOverridenSize };

        case ALayoutDirection::HORIZONTAL:
            return { mOverridenSize, static_cast<int>((15_dp).getValuePx()) };

        case ALayoutDirection::NONE:
            break;
    }
    return {};
}

void AScrollbarHandle::onLayout(glm::ivec2 size) {
    const auto margins = getMargin().occupiedSize();
    switch (mScrollbar.mDirection) {
        case ALayoutDirection::VERTICAL:
            size = { glm::max(0, mScrollbar.getWidth() - margins.x), mOverridenSize };
            break;

        case ALayoutDirection::HORIZONTAL:
            size = { mOverridenSize, glm::max(0, mScrollbar.getHeight() - margins.y) };
            break;
        case ALayoutDirection::NONE:
            break;
    }

    AView::setSize(size);
    mScrollbar.squeezeIntoCrossAxis(*this);
    AView::onLayout(getSize());
}

void AScrollbar::onLayout(glm::ivec2 size) {
    // NOTE: do NOT write the cross-axis size of the buttons and the handle into their fixed size here. The thickness of
    // this scrollbar is computed by chromeThickness() from the children's measurements, and AView::measure() returns
    // the fixed size as is; writing "size - margin" back would make the scrollbar remember its own previous thickness
    // forever (it can grow but never shrink until a style invalidation resets the fixed size). The cross-axis size is
    // applied in AScrollbarButton::onLayout / AScrollbarHandle::onLayout instead.
    //
    // The only thing we do is dropping the main-axis fixed size of the handle (i.e. ass::FixedSize { 40_dp, 4_dp }
    // for the horizontal scrollbar), because the handle length is dictated by mOverridenSize.
    const auto handleFixedSize = mHandle->getFixedSize();
    switch (mDirection) {
        case ALayoutDirection::HORIZONTAL:
            mHandle->setFixedSize({ 0, handleFixedSize.y });
            break;

        case ALayoutDirection::VERTICAL:
            mHandle->setFixedSize({ handleFixedSize.x, 0 });
            break;

        case ALayoutDirection::NONE:
            break;
    }

    updateScrollHandleSize();
    AViewContainerBase::onLayout(size);
    AViewContainerBase::onLayout(size);   // TODO(Nelonn): remove this shit
}

void AScrollbar::scrollToEnd() {
    setScroll(getMaxScroll());
    AUI_ASSERT(mCurrentScroll == getMaxScroll());
}

void AScrollbar::onScroll(const AScrollEvent& event) {
    AViewContainerBase::onScroll(event);
}


void AScrollbar::setAppearance(ass::ScrollbarAppearance::AxisValue appearance) {
    if (mAppearance != appearance) {
        mAppearance = appearance;
        updateScrollHandleSize();
    }
}

void AScrollbar::bindToScrollArea(const _<aui::AScrollAreaState>& state) {
    auto& axis = mDirection == ALayoutDirection::VERTICAL ? state->vertical : state->horizontal;
    auto synchronize = [this](const aui::ScrollMetrics& metrics) {
        mSynchronizingScrollArea = true;
        ARaiiHelper reset = [this] { mSynchronizingScrollArea = false; };
        setScrollDimensions(metrics.viewportSize, metrics.contentSize);
        setScroll(metrics.position);
    };
    connect(scrolled, this, [this, state](int position) {
        if (!mSynchronizingScrollArea) {
            (mDirection == ALayoutDirection::VERTICAL ? state->vertical : state->horizontal).scrollTo(position);
        }
    });
    connect(axis.metrics().changed, this, synchronize);
    synchronize(*axis.metrics());
}
