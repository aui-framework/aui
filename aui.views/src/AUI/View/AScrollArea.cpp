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
#include <AUI/Platform/ASurface.h>
#include <AUI/Util/ARaiiHelper.h>
#include <limits>
#include <AUI/View/AScrollAreaViewport.h>

namespace aui {
struct detail::ScrollAreaAccess {
    static bool
    update(AScrollAxis& axis, int viewportSize, int contentSize, unsigned viewportPosition, bool stickToEnd) {
        auto old = *axis.mMetrics;
        ScrollMetrics metrics {
            .position = int(std::min(viewportPosition, unsigned(std::max(contentSize - viewportSize, 0)))),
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
glm::ivec2 measureScrollContent(const _<AView>& content, glm::ivec2 viewportSize) {
    if (!content) {
        return viewportSize;
    }

    const auto minMax = content->computeMinMaxAxis();
    const auto margins = content->getMargin().occupiedSize();
    const auto width = std::max(viewportSize.x, minMax.min + margins.x);
    const auto height = content->measure(AConstraints::fixedInline(std::max(0, width - margins.x))).y + margins.y;
    return { width, std::max(viewportSize.y, height) };
}

// The default frame follows the master branch's scroll layout. Both axes may consume space,
// so measure again if reserving one scrollbar makes the other axis overflow.
class ScrollFrameLayout final : public ALinearLayout<> {
    struct Geometry {
        glm::ivec2 viewport;
        glm::ivec2 surface;
        glm::bvec2 visible;
        glm::ivec2 chrome;
    };

public:
    void layout(int x, int y, int width, int height) override {
        if (mViews.size() < 3) {
            return;
        }
        auto viewport = _cast<AScrollAreaViewport>(mViews[0]);
        auto vertical = _cast<AScrollbar>(mViews[1]);
        auto horizontal = _cast<AScrollbar>(mViews[2]);
        auto mapped = calculate(*viewport, *vertical, *horizontal, { width, height });
        viewport->setScrollSurfaceSize(mapped.surface);
        viewport->layout({ x, y }, mapped.viewport);

        vertical->setScrollDimensions(mapped.viewport.y, mapped.surface.y);
        horizontal->setScrollDimensions(mapped.viewport.x, mapped.surface.x);

        auto place = [](AScrollbar& bar, bool visible, glm::ivec2 pos, glm::ivec2 size) {
            bar.setVisibility(visible ? Visibility::VISIBLE : Visibility::GONE);
            if (!visible) {
                return;
            }
            const auto margins = bar.getMargin();
            bar.layout(pos + margins.leftTop(), glm::max(size - margins.occupiedSize(), glm::ivec2(0)));
        };
        place(*vertical, mapped.visible.y, { x + mapped.viewport.x, y }, { mapped.chrome.x, mapped.viewport.y });
        place(*horizontal, mapped.visible.x, { x, y + mapped.viewport.y }, { mapped.viewport.x, mapped.chrome.y });
    }

    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        if (mViews.size() < 3) {
            return {};
        }
        auto viewport = _cast<AScrollAreaViewport>(mViews[0]);
        auto vertical = _cast<AScrollbar>(mViews[1]);
        auto horizontal = _cast<AScrollbar>(mViews[2]);
        const auto& content = viewport->contents();
        const int maxWidth = constraints.isUnlimitedInline() ? std::numeric_limits<int>::max() : constraints.maxInline;
        const int maxHeight = constraints.isUnlimitedBlock() ? std::numeric_limits<int>::max() : constraints.maxBlock;
        if (!content) {
            return { constraints.minInline, constraints.minBlock };
        }
        // A tight zero-size probe reports room for the default scrollbar chrome.
        if (constraints.isInlineTight() && constraints.maxInline == 0 && constraints.isBlockTight() &&
            constraints.maxBlock == 0) {
            const auto barExtent = [](AScrollbar& bar) {
                if (bar.appearance() == ass::ScrollbarAppearance::NEVER) {
                    return glm::ivec2(0);
                }
                const auto measured = bar.measure(AConstraints {});
                return measured + bar.getMargin().occupiedSize();
            };
            return 2 * glm::ivec2(barExtent(*vertical).x, barExtent(*horizontal).y);
        }
        const auto naturalWidth = content->computeMinMaxAxis().max + content->getMargin().horizontal();
        const auto width = std::clamp(naturalWidth, constraints.minInline, maxWidth);
        // The window probes its minimum height at a fixed width. Counting overscan
        // rows here would grow the window on every page load and reveal the next page.
        if (constraints.isUnlimitedBlock() && !constraints.isUnlimitedInline() && viewport->hasLazyRows()) {
            return { width, constraints.minBlock };
        }
        const auto height = std::clamp(measureScrollContent(content, { width, 0 }).y, constraints.minBlock, maxHeight);
        const auto mapped = calculate(*viewport, *vertical, *horizontal, { width, height });
        return mapped.viewport +
               glm::ivec2(mapped.visible.y ? mapped.chrome.x : 0, mapped.visible.x ? mapped.chrome.y : 0);
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override {
        if (mViews.size() < 3) {
            return {};
        }
        auto viewport = _cast<AScrollAreaViewport>(mViews[0]);
        auto vertical = _cast<AScrollbar>(mViews[1]);
        const int min =
            vertical->appearance() == ass::ScrollbarAppearance::NEVER
                ? 0
                : (vertical->measure(AConstraints {}).x + vertical->getMargin().horizontal()) * 2;
        const auto& content = viewport->contents();
        return {
            .min = min,
            .max = content ? std::max(min, content->computeMinMaxAxis(height).max) : min,
        };
    }

private:
    static Geometry
    calculate(AScrollAreaViewport& viewport, AScrollbar& vertical, AScrollbar& horizontal, glm::ivec2 availableSize) {
        availableSize = glm::max(availableSize, glm::ivec2(0));
        using Appearance = ass::ScrollbarAppearance;
        const glm::ivec2 chrome {
            vertical.appearance() == Appearance::NEVER
                ? 0
                : vertical.measure(AConstraints::fixedBlock(availableSize.y)).x + vertical.getMargin().horizontal(),
            horizontal.appearance() == Appearance::NEVER
                ? 0
                : horizontal.measure(AConstraints::fixedInline(availableSize.x)).y + horizontal.getMargin().vertical(),
        };
        auto active = [](Appearance::AxisValue appearance, bool overflow) {
            return appearance == Appearance::ALWAYS || (appearance == Appearance::ON_DEMAND && overflow);
        };
        glm::bvec2 visible(horizontal.appearance() == Appearance::ALWAYS, vertical.appearance() == Appearance::ALWAYS);
        const auto viewportSize = [&](glm::bvec2 bars) {
            return glm::max(availableSize - glm::ivec2(bars.y ? chrome.x : 0, bars.x ? chrome.y : 0), glm::ivec2(0));
        };
        for (int i = 0; i < 3; ++i) {
            const auto effective = viewportSize(visible);
            const auto surface = measureScrollContent(viewport.contents(), effective);
            const glm::bvec2 next(
                active(horizontal.appearance(), surface.x > effective.x),
                active(vertical.appearance(), surface.y > effective.y));
            if (next == visible) {
                break;
            }
            visible = next;
        }
        const auto effective = viewportSize(visible);
        return { effective, measureScrollContent(viewport.contents(), effective), visible, chrome };
    }
};

// A frame lays out an empty viewport slot. The scroll area measures the content
// independently at the slot's allocated width after the frame is placed.
class ScrollViewport final : public AScrollAreaViewport {
public:
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
        return { constraints.minInline, constraints.minBlock };
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int) override { return {}; }
};

class ScrollAreaView final : public AViewContainer {
public:
    ScrollAreaView(
        _<AView> content, ScrollAreaOptions options,
        const std::function<_<AView>(_<AView>, const _<AScrollAreaState>&)>& frame)
        : mState(options.state ? std::move(options.state) : _new<AScrollAreaState>())
        , mViewport(_new<ScrollViewport>())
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
            if (!mInLayout) {
                mState->horizontal.scrollTo(scroll.x);
                mState->vertical.scrollTo(scroll.y);
            }
        });
    }

    void onLayout(glm::ivec2 size) override {
        mInLayout = true;
        ARaiiHelper reset = [this] { mInLayout = false; };
        AViewContainer::onLayout(size);
        const auto viewportSize = mViewport->getSize();
        const auto contentSize = measureScrollContent(mViewport->contents(), viewportSize);
        if (mViewport->scrollSurfaceSize() != contentSize) {
            mViewport->setScrollSurfaceSize(contentSize);
            mViewport->layout(mViewport->getPosition(), viewportSize);
        }
        const auto scroll = *mViewport->scroll();
        const auto horizontal = detail::ScrollAreaAccess::update(
            mState->horizontal, viewportSize.x, contentSize.x, scroll.x, mOptions.stickToEnd);
        const auto vertical = detail::ScrollAreaAccess::update(
            mState->vertical, viewportSize.y, contentSize.y, scroll.y, mOptions.stickToEnd);
        mViewport->setScroll({ mState->horizontal.metrics()->position, mState->vertical.metrics()->position });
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
            if (auto window = ASurface::current()) {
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
    bool mInLayout = false;
};
}   // namespace

_unique<ALayout> makeScrollFrameLayout() { return std::make_unique<ScrollFrameLayout>(); }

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
