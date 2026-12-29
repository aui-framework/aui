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

#pragma once

#include <AUI/Common/AProperty.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/View/AViewContainer.h>
#include <AUI/View/AScrollbar.h>

namespace aui {
namespace detail {
struct ScrollAreaAccess;
}

/** @brief The dimensions and position of one scroll axis, in pixels. */
struct ScrollMetrics {
    int position = 0;
    int viewportSize = 0;
    int contentSize = 0;

    [[nodiscard]] int maximum() const noexcept { return std::max(contentSize - viewportSize, 0); }
    bool operator==(const ScrollMetrics&) const = default;
};

/** @brief Read the scroll position and control an axis from a scrollbar or from application code. */
class API_AUI_VIEWS AScrollAxis {
    friend struct detail::ScrollAreaAccess;

public:
    /** @brief Observe both position and dimensions of this axis. */
    [[nodiscard]] const AProperty<ScrollMetrics>& metrics() const noexcept { return mMetrics; }

    /** @brief Set the position in pixels, clamped to the available range. */
    void scrollTo(int position);

private:
    AProperty<ScrollMetrics> mMetrics;
};

/** @brief State of one live scroll viewport. The state can outlive the viewport. */
class API_AUI_VIEWS AScrollAreaState : public AObject {
    friend struct detail::ScrollAreaAccess;

public:
    AScrollAxis horizontal;
    AScrollAxis vertical;

    /** @brief Scroll enough to reveal a descendant view. */
    void scrollTo(const _<AView>& target, bool nearestBorder = true);
    /** @brief Scroll enough to reveal a rectangle in window coordinates. */
    void scrollTo(ARect<int> target, bool nearestBorder = true);

signals:
    /** @brief Fired after the viewport and both axis dimensions have been updated. */
    emits<> dimensionsChanged;

private:
    _weak<AView> mViewport;
};

/** @brief Behaviour shared by the default scroll area and application-specific frames. */
struct ScrollAreaOptions {
    bool wheelScrollable = true;
    bool stickToEnd = false;
    ass::ScrollbarAppearance scrollbarAppearance;
    _<AScrollAreaState> state;
};

/**
 * @brief Build a scroll area with the application's own frame and scrollbars.
 * @param content The view to scroll.
 * @param options Wheel, anchoring and scrollbar settings. Provide a state to control the scroll area externally.
 * @param frame Builds a view containing the supplied viewport. It can use the state for its own scrollbars.
 */
API_AUI_VIEWS _<AViewContainer> makeScrollArea(
    _<AView> content, ScrollAreaOptions options, std::function<_<AView>(_<AView>, const _<AScrollAreaState>&)> frame);

/** @brief Layout for a viewport, a vertical scrollbar and a horizontal scrollbar, in that order. */
API_AUI_VIEWS _unique<ALayout> makeScrollFrameLayout();

namespace detail {
API_AUI_VIEWS _<AScrollAreaState> findScrollAreaState(const AView& descendant);
API_AUI_VIEWS void setScrollAreaScrollbarAppearance(AView& view, ass::ScrollbarAppearance appearance);
}   // namespace detail

/**
 * @brief A scrollable container with independent horizontal and vertical scrollbars.
 * @ingroup views_containment
 * @details
 * Start with the AUI scroll area. Give the viewport an available size using an expanding
 * layout or a size modifier. Content can exceed the viewport in either direction.
 *
 * ```cpp
 * #include <AUI/View/AScrollArea.h>
 * #include <AUI/View/ALabel.h>
 *
 * _<AView> articleView() {
 *     return aui::ScrollArea {} += {
 *         aui::Label { .text = "Chapter 1" },
 *         aui::Label { .text = "Chapter 2" },
 *     };
 * }
 * ```
 *
 * ## Copy the default component
 *
 * Expanding content fills at least the viewport on each expanding axis. Content that wraps
 * is measured at the available width after allowing for the scrollbar.
 *
 * Copy the component into your application's UI kit to change its frame and scrollbar arrangement.
 *
 * <!-- aui:component aui.views/src/AUI/View/AScrollArea.h ScrollArea_component -->
 *
 * ## Draw your own frame and scrollbars
 *
 * Copy this header into your application and use my_org::ScrollArea. The frame places a
 * viewport and two scrollbar views. Each scrollbar observes one axis's metrics and moves
 * that axis with scrollTo. Wheel handling, clipping and layout stay in AUI.
 *
 * <!-- aui:snippet examples/ui/design_system/ScrollArea.h scrollAreaKit -->
 */
/// [ScrollArea_component]
struct ScrollArea {
    ModifierArg modifier;
    bool wheelScrollable = true;
    bool stickToEnd = false;
    ass::ScrollbarAppearance scrollbarAppearance;
    _<AScrollAreaState> state;

    static _<AViewContainer> render(ScrollArea p, Children content = {}) {
        auto appearance = p.scrollbarAppearance;
        auto area = makeScrollArea(
            singleContent(std::move(content)),
            {
              .wheelScrollable = p.wheelScrollable,
              .stickToEnd = p.stickToEnd,
              .scrollbarAppearance = appearance,
              .state = std::move(p.state),
            },
            [appearance](_<AView> viewport, const _<AScrollAreaState>& state) mutable -> _<AView> {
                auto frame = _new<AViewContainer>();
                frame->setLayout(makeScrollFrameLayout());
                frame->setExpanding();
                frame->addView(std::move(viewport));
                frame->addView(makeScrollbar(state, ALayoutDirection::VERTICAL, appearance.getVertical()));
                frame->addView(makeScrollbar(state, ALayoutDirection::HORIZONTAL, appearance.getHorizontal()));
                return frame;
            });
        std::move(p.modifier).bindTo(AUI_SLOT(area)::setModifier);
        return area;
    }

private:
    static _<AScrollbar> makeScrollbar(
        const _<AScrollAreaState>& state, ALayoutDirection direction, ass::ScrollbarAppearance::AxisValue appearance) {
        auto bar = _new<AScrollbar>(direction);
        bar->setAppearance(appearance);
        bar->bindToScrollArea(state);
        return bar;
    }
};
/// [ScrollArea_component]
}   // namespace aui
