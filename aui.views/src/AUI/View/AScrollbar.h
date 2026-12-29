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

#pragma once

#include <AUI/Util/ALayoutDirection.h>
#include <AUI/Common/ATimer.h>
#include "AViewContainer.h"
#include "ASpacerExpanding.h"

class API_AUI_VIEWS AScrollbar;

namespace aui {
class AScrollAreaState;
}

class AScrollbarButton: public AView {
public:
    explicit AScrollbarButton(AScrollbar& scrollbar) : mScrollbar(scrollbar) {}

    void onLayout(glm::ivec2 size) override;

private:
    AScrollbar& mScrollbar;
};
class AScrollbarHandle: public AView {friend class API_AUI_VIEWS AScrollbar;

private:
    bool mDragging = false;
    int mInitialScroll = 0;
    glm::vec2 mInitialMousePos;

public:
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;
    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override;
    void onLayout(glm::ivec2 size) override;
    void onPointerMove(glm::vec2 pos, const APointerMoveEvent& event) override;
    void onPointerPressed(const APointerPressedEvent& event) override;
    void onPointerReleased(const APointerReleasedEvent& event) override;
    void setOverridenSize(int overridenSize) {
        if (mOverridenSize == overridenSize) {
            return;
        }
        mOverridenSize = overridenSize;
        requestLayout();
        redraw();
    }

private:
    explicit AScrollbarHandle(AScrollbar& scrollbar) : mScrollbar(scrollbar) {}

    AScrollbar& mScrollbar;
    int mOverridenSize = 0;
};

class AScrollbarOffsetSpacer: public ASpacerExpanding {
public:
    AScrollbarOffsetSpacer(): ASpacerExpanding(0, 0) {

    }
    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override { return {}; }
};

/**
 * @brief A single scrollbar
 *
 * ![](imgs/views/AScrollbar.png)
 *
 * @ingroup views_containment
 * @see aui::ScrollArea
 * @see ASlider
 */
class API_AUI_VIEWS AScrollbar: public AViewContainerBase {
    friend class AScrollbarHandle;
    friend class AScrollbarButton;
public:

    explicit AScrollbar(ALayoutDirection direction = ALayoutDirection::VERTICAL);

    [[nodiscard]] int getCurrentScroll() const {
        return mCurrentScroll;
    }

    void setScrollDimensions(size_t viewportSize, size_t fullSize);
    void updateScrollHandleSize();
    void setScroll(int scroll);

    void scroll(int delta) noexcept {
        setScroll(mCurrentScroll + delta);
    }

    void onScroll(float& delta);

    void onScroll(const AScrollEvent& event) override;

    /**
     * @brief Set stick to end.
     * @param stickToEnd
     * @details
     * When scroll area dimensions is updated (an element added to scroll area) if the scrollbar was scrolled to the end
     * (bottom) the scrollbar automatically scrolls to the ends, keeping the scroll position in place.
     */
    void setStickToEnd(bool stickToEnd) {
        if (stickToEnd) {
            mStickToEnd = StickToEnd{
                .locked = true,
            };
            scrollToEnd();
        } else {
            mStickToEnd.reset();
        }
    }

    [[nodiscard]] ass::ScrollbarAppearance::AxisValue appearance() const noexcept { return mAppearance; }

    void setAppearance(ass::ScrollbarAppearance::AxisValue appearance);

    /** @brief Bind the default scrollbar to the matching axis of a scroll area. */
    void bindToScrollArea(const _<aui::AScrollAreaState>& state);

    [[nodiscard]] ALayoutDirection direction() const noexcept { return mDirection; }

    void scrollToStart() {
        setScroll(0);
    }

    void scrollToEnd();

    float getAvailableSpaceForSpacer();

    void updateScrollHandleOffset(int max);

    void onPointerPressed(const APointerPressedEvent& event) override;

    void onLayout(glm::ivec2 size) override;
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;
    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override;

    static const _<ATimer>& buttonTimer();


    /**
     * @return max scroll of this scrollbar.
     * @details
     * If viewport size is larger than content size (in the case when contents fit in the viewport), 0 is
     * returned.
     */
    std::size_t getMaxScroll() const noexcept {
        if (mFullSize <= mViewportSize) {
            return 0;
        }

        return mFullSize - mViewportSize;
    }

signals:

    emits<int> scrolled;

    emits<int> updatedMaxScroll;

    emits<> triggeredManually;

protected:
    ALayoutDirection mDirection;
    _<ASpacerExpanding> mOffsetSpacer;
    _<AScrollbarHandle> mHandle;
    _<AScrollbarButton> mForwardButton;
    _<AScrollbarButton> mBackwardButton;

    size_t mViewportSize = 0, mFullSize = 0;
    int mCurrentScroll = 0;

    void setOffset(size_t o);

    void scrollForward();
    void scrollBackward();

    void handleScrollbar(float delta, int baseScroll);

    /**
     * @brief Shrinks the child so that it does not stick out of our cross axis.
     * @details
     * ass::FixedSize is law for AView::setSize, so a scrollbar that was laid out thinner than its chrome (i.e. an
     * ass::FixedSize on the scrollbar itself) would have its arrows and handle sticking out. Writing the cross axis
     * into the child's own fixed size instead would feed back into AScrollbar::chromeThickness, making this scrollbar
     * remember its previous thickness, see AScrollbar::onLayout.
     */
    void squeezeIntoCrossAxis(AView& child) const noexcept;


private:
    struct StickToEnd {
        /**
         * @brief The stick-to-end behaviour is not overridden by the user.
         */
        bool locked = true;
    };
    /**
     * @brief Stick-to-end behaviour enabled or not.
     * @details
     * Empty = disabled.
     *
     * @see AScrollbar::setStickToEnd()
     */
    AOptional<StickToEnd> mStickToEnd;
    bool mSynchronizingScrollArea = false;
    ass::ScrollbarAppearance::AxisValue mAppearance = ass::ScrollbarAppearance::ON_DEMAND;

    int getMeasuredButtonOccupiedSpace(const _<AView>& view) const;
    int getMeasuredHandleOccupiedSpace() const;
    int chromeThickness() const;
    int minimumChromeLength() const;
};
