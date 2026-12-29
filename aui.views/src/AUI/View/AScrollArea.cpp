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

#include "AScrollArea.h"

#include <AUI/Layout/AStackedLayout.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/View/AScrollAreaViewport.h>

namespace aui {
struct detail::ScrollAreaAccess {
    static bool update(AScrollAxis& axis, int viewportSize, int contentSize, bool stickToEnd) {
        auto old = *axis.mMetrics;
        ScrollMetrics metrics {
            .position = old.position,
            .viewportSize = viewportSize,
            .contentSize = contentSize,
        };
        metrics.position =
            stickToEnd && old.position == old.maximum()
                ? metrics.maximum()
                : std::min(metrics.position, metrics.maximum());
        if (old != metrics) {
            axis.mMetrics = metrics;
        }
        return old.viewportSize != viewportSize || old.contentSize != contentSize;
    }

    static void attach(AScrollAreaState& state, const _<AView>& viewport) { state.mViewport = viewport; }
};

void AScrollAxis::scrollTo(int position) {
    auto metrics = *mMetrics;
    metrics.position = std::clamp(position, 0, metrics.maximum());
    if (metrics != *mMetrics) {
        mMetrics = metrics;
    }
}

void AScrollAreaState::scrollTo(const _<AView>& target, bool nearestBorder) {
    if (target) {
        scrollTo(
            ARect<int>::fromTopLeftPositionAndSize(target->getPositionInWindow(), target->getSize()), nearestBorder);
    }
}

void AScrollAreaState::scrollTo(ARect<int> target, bool nearestBorder) {
    auto viewport = mViewport.lock();
    if (!viewport) {
        return;
    }
    const auto offset = target.leftTop() - viewport->getPositionInWindow();
    const auto size = viewport->getSize();
    const auto delta = [&](int start, int end) {
        if (!nearestBorder || start < 0) {
            return start;
        }
        return std::max(end, 0);
    };
    horizontal.scrollTo(horizontal.metrics()->position + delta(offset.x, offset.x + target.size().x - size.x));
    vertical.scrollTo(vertical.metrics()->position + delta(offset.y, offset.y + target.size().y - size.y));
}

namespace {
class ScrollAreaView final : public AViewContainer {
public:
    ScrollAreaView(
        _<AView> content, ScrollAreaOptions options,
        const std::function<_<AView>(_<AView>, const _<AScrollAreaState>&)>& frame)
      : mState(options.state ? std::move(options.state) : _new<AScrollAreaState>())
      , mViewport(_new<AScrollAreaViewport>())
      , mOptions(std::move(options)) {
        addAssName(".scroll-area");
        addAssName("AScrollArea");
        mViewport->addAssName(".scroll-viewport");
        mViewport->setExpanding();
        mViewport->setContents(std::move(content));
        detail::ScrollAreaAccess::attach(*mState, mViewport);
        setLayout(std::make_unique<AStackedLayout>());
        setExpanding();
        addView(frame(mViewport, mState));

        connect(mState->horizontal.metrics().changed, this, [this](const ScrollMetrics& metrics) {
            mViewport->setScrollX(metrics.position);
        });
        connect(mState->vertical.metrics().changed, this, [this](const ScrollMetrics& metrics) {
            mViewport->setScrollY(metrics.position);
        });
        connect(mViewport->scroll().changed, this, [this](glm::uvec2 scroll) {
            mState->horizontal.scrollTo(scroll.x);
            mState->vertical.scrollTo(scroll.y);
        });
    }

    int getContentMinimumWidth() override {
        const auto& content = mViewport->contents();
        return getExpandingHorizontal()
                   ? 0
                   : AViewContainer::getContentMinimumWidth() + (content ? content->getMinimumSizePlusMargin().x : 0);
    }

    int getContentMinimumHeight() override {
        const auto& content = mViewport->contents();
        return getExpandingVertical()
                   ? 0
                   : AViewContainer::getContentMinimumHeight() + (content ? content->getMinimumSizePlusMargin().y : 0);
    }

    void applyGeometryToChildren() override {
        AViewContainer::applyGeometryToChildren();
        mViewport->applyGeometryToChildrenIfNecessary();
        const auto& content = mViewport->contents();
        const auto contentSize = content ? content->getMinimumSizePlusMargin() : glm::ivec2(0);
        const auto viewportSize = mViewport->getSize();
        const auto horizontal =
            detail::ScrollAreaAccess::update(mState->horizontal, viewportSize.x, contentSize.x, mOptions.stickToEnd);
        const auto vertical =
            detail::ScrollAreaAccess::update(mState->vertical, viewportSize.y, contentSize.y, mOptions.stickToEnd);
        if (horizontal || vertical) {
            emit mState->dimensionsChanged;
        }
    }

    void onScroll(const AScrollEvent& event) override {
        AViewContainer::onScroll(event);
        if (!mOptions.wheelScrollable) {
            return;
        }
        auto scroll = [](AScrollAxis& axis, float& delta, ass::ScrollbarAppearance::AxisValue appearance) {
            if (appearance == ass::ScrollbarAppearance::NEVER || delta == 0.f) {
                return false;
            }
            const auto prior = *axis.metrics();
            const auto next = std::clamp(double(prior.position) + delta, 0., double(prior.maximum()));
            axis.scrollTo(int(next));
            const auto consumed = axis.metrics()->position - prior.position;
            delta -= float(consumed);
            return consumed != 0;
        };
        const auto horizontal = scroll(mState->horizontal, event.delta.x, mOptions.scrollbarAppearance.getHorizontal());
        const auto vertical = scroll(mState->vertical, event.delta.y, mOptions.scrollbarAppearance.getVertical());
        if (horizontal || vertical) {
            if (auto window = AWindow::current()) {
                window->preventClickOnPointerRelease();
            }
        }
    }

    void setScrollbarAppearance(ass::ScrollbarAppearance appearance) {
        mOptions.scrollbarAppearance = appearance;
        const auto& frame = getViews().front();
        if (auto container = _cast<AViewContainerBase>(frame)) {
            for (const auto& child : container->getViews()) {
                if (auto bar = _cast<AScrollbar>(child)) {
                    bar->setAppearance(
                        bar->direction() == ALayoutDirection::VERTICAL
                            ? appearance.getVertical()
                            : appearance.getHorizontal());
                }
            }
        }
    }

    const _<AScrollAreaState>& state() const noexcept { return mState; }

private:
    _<AScrollAreaState> mState;
    _<AScrollAreaViewport> mViewport;
    ScrollAreaOptions mOptions;
};
}   // namespace

_<AViewContainer> makeScrollArea(
    _<AView> content, ScrollAreaOptions options, std::function<_<AView>(_<AView>, const _<AScrollAreaState>&)> frame) {
    return _new<ScrollAreaView>(std::move(content), std::move(options), frame);
}

_<AScrollAreaState> detail::findScrollAreaState(const AView& descendant) {
    for (auto parent = descendant.getParent(); parent; parent = parent->getParent()) {
        if (auto area = dynamic_cast<const ScrollAreaView*>(parent)) {
            return area->state();
        }
    }
    return {};
}

void detail::setScrollAreaScrollbarAppearance(AView& view, ass::ScrollbarAppearance appearance) {
    if (auto area = dynamic_cast<ScrollAreaView*>(&view)) {
        area->setScrollbarAppearance(appearance);
    }
}
}   // namespace aui
