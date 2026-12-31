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

#include <range/v3/all.hpp>
#include "AForEachUI.h"
#include <AUI/Layout/AAbsoluteLayout.h>

static constexpr auto RENDER_TO_TEXTURE_TILE_SIZE = 256;
static constexpr auto INFLATE_THRESHOLD_PX = RENDER_TO_TEXTURE_TILE_SIZE / 2;
static constexpr auto INFLATE_STEP_PX = RENDER_TO_TEXTURE_TILE_SIZE * 2;
static constexpr auto POTENTIAL_PERFORMANCE_ISSUE_VIEWS_COUNT_THRESHOLD = 100;
static constexpr auto INITIAL_MEASUREMENT_VIEWS_COUNT_LIMIT = 64;
using aui::for_each_ui::detail::LOG_TAG;

void AForEachUIBase::setModelImpl(AForEachUIBase::List model) {
    if (auto w = getWindow()) {
        mLastKnownWindow = w;
    }
    putOurViewsToSharedCache();
    mViewsModelCapabilities = model.capabilities();
    mViewsModel = std::move(model);
    mLastOnLayoutSize = {};

    ensureViewport();
    if (auto viewport = mViewport.lock();
        viewport && getLayout() && getParent() != nullptr && !isModelEmpty() && getWidth() > 0 && getHeight() > 0) {
        mCache.emplace();
        mLastInflatedScroll = glm::ivec2(*viewport->scroll());
        inflate();
        clearUnusedSharedCacheEntries();
    } else {
        mLastInflatedScroll.reset();
    }

    requestLayout();
    redraw();
}

void AForEachUIBase::putOurViewsToSharedCache() {
    removeAllViews();
    mPendingSharedCacheKeys.clear();
    if (!mCache) {
        return;
    }
    if (auto viewsCache = getViewsCache()) {
        for (auto& e : mCache->items) {
            (*viewsCache)[e.id] = std::move(e.view);
            mPendingSharedCacheKeys << e.id;
//            ALOG_DEBUG(LOG_TAG) << this << "(" << AReflect::name(this) << ") Cached view for id: " << e.id;
        }
        if (!mPendingSharedCacheKeys.empty()) {
            getThread()->enqueue([viewsCache] {
                viewsCache->clear();
            });
        }
    }
    mCache.reset();
}

glm::ivec2 AForEachUIBase::onIntrinsicMeasure(AConstraints constraints) {
    if (isModelEmpty()) {
        return {
            constraints.isUnlimitedInline() ? constraints.minInline
                                            : std::clamp(0, constraints.minInline, constraints.maxInline),
            constraints.isUnlimitedBlock() ? constraints.minBlock
                                           : std::clamp(0, constraints.minBlock, constraints.maxBlock),
        };
    }

    ensureViewport();
    if (measurementRequiresFullMaterialization(constraints)) {
        materializeAllViewsForMeasurement();
        AUI_DEFER {
            restoreLazyViewportAfterMeasurement();
        };
    } else {
        ensureViewsForMeasurement(constraints);
    }

    const auto minMax =
        AViewContainerBase::onComputeIntrinsicMinMaxAxis(constraints.isUnlimitedBlock() ? -1 : constraints.maxBlock);
    const int width = constraints.isUnlimitedInline()
        ? std::max(minMax.max, constraints.minInline)
        : std::clamp(minMax.max, constraints.minInline, constraints.maxInline);

    return AViewContainerBase::onIntrinsicMeasure({
        .minInline = width,
        .maxInline = width,
        .minBlock = constraints.minBlock,
        .maxBlock = constraints.maxBlock,
    });
}

AMinMaxAxis AForEachUIBase::onComputeIntrinsicMinMaxAxis(int height) {
    if (isModelEmpty()) {
        return {};
    }

    ensureViewport();
    if (mViewport.lock()) {
        ensureViewsForMeasurement({});
        return AViewContainerBase::onComputeIntrinsicMinMaxAxis(height);
    }
    materializeAllViewsForMeasurement();
    return AViewContainerBase::onComputeIntrinsicMinMaxAxis(height);
}

void AForEachUIBase::onViewGraphSubtreeChanged() {
//    ALOG_DEBUG(LOG_TAG) << this << "(" << AReflect::name(this) << ") onViewGraphSubtreeChanged";
    AViewContainerBase::onViewGraphSubtreeChanged();
    if (auto w = getWindow()) {
        mLastKnownWindow = w;
    }

    AUI_DEFER {
        // if parent [AUI_DECLARATIVE_FOR] was invalidated, it would call ours onViewGraphSubtreeChanged. We might depend
        // on parent's [AUI_DECLARATIVE_FOR] subrange, so we put our views to shared cache.
        putOurViewsToSharedCache();
    };

    AUI_NULLSAFE(mViewport.lock())->scroll().changed.clearAllOutgoingConnectionsWith(this);
    auto viewport = findViewport();
    if (!viewport) {
        mViewport.reset();
        return;
    }

    connect(viewport->scroll().changed, [this](glm::uvec2 scroll) {
        static ASpinlockMutex ignoreScrollUpdates;
        auto lock = aui::ptr::manage_shared(new std::unique_lock(ignoreScrollUpdates, std::try_to_lock));
        if (!lock->owns_lock()) {
            return;
        }
        const auto diffVec = glm::ivec2(scroll) - mLastInflatedScroll.valueOr(glm::ivec2 { 0 });
        const auto diff = diffVec.x + diffVec.y;
        if (glm::abs(diff) < INFLATE_THRESHOLD_PX) {
            return;
        }
        mLastInflatedScroll = glm::ivec2(scroll);

        getThread()->enqueue([this, keepMeAlive = shared_from_this(), diff, viewport = mViewport.lock(), lock = std::move(lock)] {
            if (getParent() == nullptr) {
                // lost parent before queue message was processed - no need to operate.
                return;
            }
            inflate({ .backward = diff < 0, .forward = diff > 0 });
            mLastInflatedScroll = *viewport->scroll();
        });
    });
    mLastInflatedScroll.reset();
    mViewport = std::move(viewport);
}

void AForEachUIBase::onLayout(glm::ivec2 size) {
    if (auto window = getWindow()) {
        mLastKnownWindow = window;
    }
    if (!getLayout()) {
        AViewContainerBase::onLayout(size);
        clearUnusedSharedCacheEntries();
        mLastOnLayoutSize = size;
        return;
    }

    auto viewport = mViewport.lock();
    if (!viewport) {
        if (!mCache) {
            mCache.emplace();
            removeAllViews();
            for (auto i = mViewsModel.begin(); i != mViewsModel.end(); ++i) {
                addView(i);
            }
        }
        AViewContainerBase::onLayout(size);
        clearUnusedSharedCacheEntries();
        mLastOnLayoutSize = size;
        return;
    }

    if (!mLastInflatedScroll) {
        mLastInflatedScroll = -calculateOffsetWithinViewportSlidingSurface();
    }

    if (!mCache) {
        mCache.emplace();
        inflate();
    }

    if (getViews().empty()) {
        AViewContainerBase::onLayout(size);
        clearUnusedSharedCacheEntries();
        mLastOnLayoutSize = size;
        return;
    }

    int diff = [&] {
        switch (getLayout()->getLayoutDirection()) {
            case ALayoutDirection::HORIZONTAL:
                return mLastOnLayoutSize.x - size.x;

            case ALayoutDirection::VERTICAL:
                return mLastOnLayoutSize.y - size.y;

            case ALayoutDirection::NONE:
                break;
        }
        return 0;
    }();
    if (diff == 0) {
        AViewContainerBase::onLayout(size);
        clearUnusedSharedCacheEntries();
        mLastOnLayoutSize = size;
        return;
    }
    inflate({ .backward = diff < 0, .forward = diff > 0 });
    AViewContainerBase::onLayout(size);
    clearUnusedSharedCacheEntries();
    mLastOnLayoutSize = size;
}

void AForEachUIBase::inflate(aui::for_each_ui::detail::InflateOpts opts) {
    AUI_ASSERT(opts.forward || opts.backward);

#if AUI_DEBUG
    const auto prevViewsCount = getViews().size();
    AUI_DEFER {
        if (glm::abs(int(prevViewsCount) - int(getViews().size())) > POTENTIAL_PERFORMANCE_ISSUE_VIEWS_COUNT_THRESHOLD) {
            aui::logger().warn(LOG_TAG)
                << "It appears like a large update to inflated AForEachUIBase views caused (view count "
                << prevViewsCount << " -> " << getViews().size()
                << "), which signals about a potential performance issue. If you really intend to work with >"
                << POTENTIAL_PERFORMANCE_ISSUE_VIEWS_COUNT_THRESHOLD
                << " views visible, you might end up ignoring this warning (it appears on debug build only). "
                   "Otherwise, "
                   "please report it.";
        }
    };
#endif
    ensureViewport();
    const auto viewport = mViewport.lock();

    bool needsMinSizeUpdate = false;

    auto posWithinSlidingSurface = calculateOffsetWithinViewportSlidingSurface();
    auto lastScroll = glm::max(mLastInflatedScroll.valueOr(glm::ivec2(0)), glm::ivec2(0));

    // remove old views
    if (mViewsModelCapabilities.implementsOperatorMinusMinus) {
        if (opts.backward && mCache) {
            [&] {
                const auto uninflateFrom =
                    lastScroll - posWithinSlidingSurface + glm::ivec2(INFLATE_STEP_PX) + viewport->getSize() * 3;
                auto firstValidView =
                    ranges::find_if(getViews() | ranges::views::reverse, [&](const _<AView>& view) {
                        return glm::all(glm::lessThanEqual(view->getPosition(), uninflateFrom));
                    }).base();
                if (firstValidView == getViews().end()) {
                    return;
                }
                removeViews({ firstValidView, getViews().end() });
            }();
        }
        if (opts.forward) {
            [&] {
                const auto uninflateFrom =
                    lastScroll - posWithinSlidingSurface - glm::ivec2(INFLATE_STEP_PX) - viewport->getSize() * 2;
                auto firstValidView = ranges::find_if(getViews(), [&](const _<AView>& view) {
                    return glm::all(glm::greaterThan(view->getPosition() + view->getSize(), uninflateFrom));
                });
                if (firstValidView == getViews().begin()) {
                    return;
                }
                if (firstValidView == getViews().end()) {
                    return;
                }

                removeViews({ getViews().begin(), firstValidView });
            }();
        }
    }

    const auto end = mViewsModel.end();
    // append new views
    if (opts.backward && mCache && !mCache->items.empty() && mViewsModelCapabilities.implementsOperatorMinusMinus) {
        auto inflateTill =
            lastScroll - glm::ivec2(INFLATE_STEP_PX) - posWithinSlidingSurface - getViews().first()->getPosition();
        for (auto it = mCache->items.first().iterator;
             it != mViewsModel.begin() && glm::all(glm::lessThanEqual(inflateTill, glm::ivec2(0)));) {
            --it;
            auto prevFirstView = getViews().first();
            addView(it, 0);

            viewport->compensateLayoutUpdatesByScroll(
                prevFirstView, [this] { AViewContainerBase::onLayout(getSize()); }, axisMask());
            auto diff = prevFirstView->getPosition() - getViews().first()->getPosition();
            inflateTill += diff;

            if (it == mViewsModel.begin()) {
                break;
            }
        }
    }

    if (opts.forward) {
        const auto inflateTill =
            viewport->getSize() + glm::ivec2(INFLATE_STEP_PX) + lastScroll - posWithinSlidingSurface;
        auto it = [&] {
            if (mCache) {
                if (!mCache->items.empty()) {
                    auto it = mCache->items.last().iterator;
                    ++it;
                    return it;
                }
            }
            return mViewsModel.begin();
        }();
        for (; it != end; ++it) {
            if (!getViews().empty()) {
                const auto& lastView = getViews().last();
                if (glm::any(glm::greaterThanEqual(lastView->getPosition() + lastView->getSize(), inflateTill))) {
                    break;
                }
            }
            addView(it);
            needsMinSizeUpdate = true;
            viewport->compensateLayoutUpdatesByScroll(
                getViews().first(), [this] { AViewContainerBase::onLayout(getSize()); }, axisMask());
        }
    }

    if (needsMinSizeUpdate) {
        requestLayout();
    }
}

glm::ivec2 AForEachUIBase::calculateOffsetWithinViewportSlidingSurface() {
    auto viewport = mViewport.lock();
    AUI_ASSERTX(viewport != nullptr, "can't be used without a viewport set");
    AUI_ASSERTX(getParent() != nullptr, "parent is undefined");

    glm::ivec2 accumulator {};
    for (AView* p = this; p != nullptr; p = p->getParent()) {
        if (viewport.get() == p->getParent()) {
            return accumulator;
        }
        accumulator += p->getPosition();
    }
    aui::logger().err(LOG_TAG) << "Divergent mViewport! this = " << this;
    //    AUI_ASSERT_NO_CONDITION("divergent mViewport");
    return {};
}

void AForEachUIBase::addView(List::iterator iterator, AOptional<std::size_t> index) {
    if (!mCache) {
        if (index) {
            AViewContainerBase::addView(*index, (*iterator).view);
        } else {
            AViewContainerBase::addView((*iterator).view);
        }
        return;
    }
    AUI_ASSERT(getViews().size() == mCache->items.size());
    Cache::LazyListItemInfo entry { *iterator };
    if (index) {
        AViewContainerBase::addView(*index, entry.view);
    } else {
        AViewContainerBase::addView(entry.view);
    }
    auto at = mCache->items.end();
    if (index) {
        at = mCache->items.begin() + *index;
    }
    entry.iterator = std::move(iterator);
    mCache->items.insert(at, std::move(entry));
}

void AForEachUIBase::removeViews(aui::range<AVector<_<AView>>::const_iterator> iterators) {
    if (!mCache) {
        AViewContainerBase::removeViews(iterators);
        return;
    }
    AUI_ASSERT(getViews().size() == mCache->items.size());
    auto idx = std::distance(getViews().begin(), iterators.begin());
    auto size = iterators.size();
    AViewContainerBase::removeViews(iterators);
    mCache->items.erase(mCache->items.begin() + idx, mCache->items.begin() + idx + size);
}

glm::ivec2 AForEachUIBase::axisMask() {
    if (getLayout()->getLayoutDirection() == ALayoutDirection::HORIZONTAL) {
        return glm::ivec2 { 1, 0 };
    }
    return glm::ivec2 { 0, 1 };
}

_<AScrollAreaViewport> AForEachUIBase::findViewport() {
    if (dynamic_cast<AAbsoluteLayout*>(getLayout().get())) {
        // lazy semantics rely on the views following each other in the layout. AAbsoluteLayout places them
        // arbitrarily, so the visible range can't be derived: present everything.
        return nullptr;
    }
    for (auto p = getParent(); p != nullptr; p = p->getParent()) {
        try {
            if (auto viewport = _cast<AScrollAreaViewport>(p->shared_from_this())) {
                return viewport;
            }
        } catch (const std::bad_weak_ptr&) {
            return nullptr;
        }
    }
    return nullptr;
}

void AForEachUIBase::ensureViewport() {
    if (mViewport.lock()) {
        return;
    }
    mViewport = findViewport();
}

void AForEachUIBase::ensureViewsForMeasurement(AConstraints constraints) {
    ensureViewport();

    if (mViewport.lock()) {
        ensureViewsForLazyMeasurement(constraints);
        return;
    }

    if (mCache) {
        if (!getViews().empty()) {
            return;
        }
        mCache->items.clear();
    } else {
        mCache.emplace();
    }

    for (auto i = mViewsModel.begin(); i != mViewsModel.end(); ++i) {
        addView(i);
    }
}

void AForEachUIBase::ensureViewsForLazyMeasurement(AConstraints constraints) {
    if (mCache) {
        if (!getViews().empty()) {
            return;
        }
        mCache->items.clear();
    } else {
        mCache.emplace();
    }

    auto it = mViewsModel.begin();
    const auto end = mViewsModel.end();
    if (it == end) {
        return;
    }

    const auto direction = getLayout()
        ? getLayout()->getLayoutDirection()
        : ALayoutDirection::VERTICAL;
    const int targetPrimarySpan = [&] {
        auto viewport = mViewport.lock();
        switch (direction) {
            case ALayoutDirection::HORIZONTAL:
                if (viewport && viewport->getWidth() > 0) {
                    return viewport->getWidth() + INFLATE_STEP_PX;
                }
                if (!constraints.isUnlimitedInline()) {
                    return constraints.maxInline + INFLATE_STEP_PX;
                }
                return INFLATE_STEP_PX;

            case ALayoutDirection::VERTICAL:
                if (viewport && viewport->getHeight() > 0) {
                    return viewport->getHeight() + INFLATE_STEP_PX;
                }
                if (!constraints.isUnlimitedBlock()) {
                    return constraints.maxBlock + INFLATE_STEP_PX;
                }
                return INFLATE_STEP_PX;

            case ALayoutDirection::NONE:
                break;
        }
        return INFLATE_STEP_PX;
    }();

    for (std::size_t added = 0; it != end && added < INITIAL_MEASUREMENT_VIEWS_COUNT_LIMIT; ++it, ++added) {
        addView(it);

        if (targetPrimarySpan <= 0) {
            break;
        }

        const auto measured = AViewContainerBase::onIntrinsicMeasure(constraints);
        const int primarySpan = direction == ALayoutDirection::HORIZONTAL ? measured.x : measured.y;
        if (primarySpan >= targetPrimarySpan) {
            break;
        }
    }
}

void AForEachUIBase::materializeAllViewsForMeasurement() {
    if (mCache && !getViews().empty() && !mViewport.lock()) {
        // without a viewport, every view is already materialized (see ensureViewsForMeasurement and onLayout). Don't
        // recreate them: it throws away the views that have just been laid out, and they are not laid out again
        // unless the layout is requested - which the recreation itself does.
        return;
    }
    if (mCache) {
        removeAllViews();
        mCache->items.clear();
    } else {
        mCache.emplace();
    }

    for (auto i = mViewsModel.begin(); i != mViewsModel.end(); ++i) {
        addView(i);
    }
}

void AForEachUIBase::restoreLazyViewportAfterMeasurement() {
    if (!mViewport.lock()) {
        return;
    }
    putOurViewsToSharedCache();
    mCache.emplace();
    mLastInflatedScroll.reset();
    inflate();
}

void AForEachUIBase::clearUnusedSharedCacheEntries() {
    if (mPendingSharedCacheKeys.empty() && !mCache) {
        return;
    }
    if (auto viewsCache = getViewsCache()) {
        if (mCache) {
            for (const auto& item : mCache->items) {
                if (auto cached = viewsCache->contains(item.id)) {
                    viewsCache->erase(*cached);
                }
            }
        }
        for (const auto key : mPendingSharedCacheKeys) {
            if (auto cached = viewsCache->contains(key)) {
                viewsCache->erase(*cached);
            }
        }
    }
    mPendingSharedCacheKeys.clear();
}

bool AForEachUIBase::measurementRequiresFullMaterialization(AConstraints constraints) const {
    if (mViewport.lock()) {
        return false;
    }
    if (!getLayout()) {
        return true;
    }
    switch (getLayout()->getLayoutDirection()) {
        case ALayoutDirection::HORIZONTAL:
            return constraints.isUnlimitedInline();
        case ALayoutDirection::VERTICAL:
            return constraints.isUnlimitedBlock();
        case ALayoutDirection::NONE:
            return true;
    }
    return true;
}

bool AForEachUIBase::isModelEmpty() const {
    return mViewsModel.begin() == mViewsModel.end();
}
