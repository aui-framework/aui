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

#include <range/v3/view/transform.hpp>

#include "AScrollAreaViewport.h"
#include <AUI/Util/Declarative/Containers.h>
#include "AViewContainer.h"
#include <AUI/Model/IListModel.h>
#include <functional>
#include <AUI/Model/AListModelAdapter.h>
#include <AUI/Util/ADataBinding.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Traits/any_view.h>
#include <AUI/Hash.h>

namespace aui::for_each_ui {

/**
 * @brief Key, used to avoid view instantiation on AForEachUI::setModelImpl.
 * @details
 * Typically consists of a hash of underlying value.
 */
using Key = std::size_t;

template<typename T>
constexpr aui::for_each_ui::Key defaultKey(const T& value) {
    return std::hash<AByteBufferView>{}(AByteBufferView::fromRaw(value));
}

template<>
inline aui::for_each_ui::Key defaultKey(const AString& value) {
    return std::hash<AString>{}(value);
}

namespace detail {
struct InflateOpts {
    bool backward = true;
    bool forward = true;
};
using ViewsSharedCache = AMap<aui::for_each_ui::Key, _<AView>>;
}   // namespace detail
}   // namespace aui::for_each_ui

class API_AUI_VIEWS AForEachUIBase : public AViewContainerBase {
public:
    struct Entry {
        _<AView> view;
        aui::for_each_ui::Key id;
    };

    using List = aui::any_view<Entry>;
    AForEachUIBase() {}
    ~AForEachUIBase() override;
    void onLayout(glm::ivec2 size) override;

protected:
    struct Cache {
        struct LazyListItemInfo : Entry {
            List::iterator iterator;
        };
        AVector<LazyListItemInfo> items;
        std::size_t firstIndex = 0;
    };

    AOptional<Cache> mCache;
    glm::ivec2 mLastViewportSize = {0, 0};

    void onViewGraphSubtreeChanged() override;
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;
    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override;

    /**
     * @brief Notifies that range was changed or iterators might have invalidated.
     */
    void setModelImpl(List model);

    /**
     * @brief Returns a cache of views, if any.
     * @details
     * Called by `setModelImpl`. The implementation might then use the shared cache to return views from `List` range.
     *
     * The implementation is responsible to clean up the cache.
     */
    virtual aui::for_each_ui::detail::ViewsSharedCache* getViewsCache() = 0;

    void putOurViewsToSharedCache();

private:
    _weak<AScrollAreaViewport> mViewport;
    bool mScrollUpdateQueued = false;
    bool mTracksLazyRows = false;
    List mViewsModel;
    aui::dyn_range_capabilities mViewsModelCapabilities {};
    AOptional<glm::ivec2> mLastInflatedScroll {};
    AVector<aui::for_each_ui::Key> mPendingSharedCacheKeys;

    void ensureViewsForMeasurement(AConstraints constraints);
    void ensureViewsForLazyMeasurement(AConstraints constraints);
    void materializeAllViewsForMeasurement();
    void clearUnusedSharedCacheEntries();
    bool isModelEmpty() const;

    void addView(List::iterator iterator, AOptional<std::size_t> index = std::nullopt);
    void removeViews(aui::range<AVector<_<AView>>::const_iterator> iterators);

    void inflate(aui::for_each_ui::detail::InflateOpts opts = {});
    void layoutLazyWindow();
    glm::ivec2 calculateOffsetWithinViewportSlidingSurface();
    glm::ivec2 axisMask();

    _<AScrollAreaViewport> findViewport();
    void ensureViewport();
    void detachViewport();

};

namespace aui::detail {
template <typename Factory, typename T>
concept RangeFactory = requires(Factory&& factory) {
    { factory } -> aui::invocable;
    { factory() } -> aui::range_consisting_of<T>;
};
}   // namespace aui::detail


/**
 * ---
 * title: Lists
 * icon: material/view-list
 * ---
 *
 * @brief Customizable lists display.
 *
 * ![](imgs/views/AForEachUI.png)
 *
 * @ingroup views_containment
 * @ingroup reactive
 * @details
 * Many apps need to display collections of items. This document explains how you can efficiently do this in AUI.
 *
 * <!-- aui:experimental -->
 * <!-- aui:index_alias AUI_FOR -->
 *
 * Used to lazily present possibly large or infinite linear non-hierarchical sequences of data.
 *
 * If you are familiar with RecyclerView/LazyColumn/LazyRow/LazyVStack/LazyHStack, AForEachUI follows the same set
 * of principles; with an exception: AForEachUI does not provide a scrollable area on its own.
 *
 * ## API surface
 *
 * AForEachUI is created by using [AUI_FOR] macro.
 *
 * [AUI_FOR] mimics *ranged for loop* semantically.
 *
 * ```cpp
 * static const std::array users = { "Foo", "Bar", "Lol" };
 * for (const auto& user : users) {
 *   fmt::println("{}", user);
 * }
 * ```
 * ```cpp
 * static const std::array users = { "Foo", "Bar", "Lol" };
 * ...
 * aui::setContent(*window, aui::ScrollArea { .modifier = ass::FixedSize { 150_dp, 200_dp } } += {
 *     aui::Vertical {} += AUI_FOR(user, users) {
 *         return aui::Label { .text = "{}"_format(user) };
 *     },
 * });
 * ```
 *
 * ![](imgs/UIDeclarativeForTest.Example_.png)
 *
 * The layout component controls the list's arrangement and modifier. Replace `Vertical` with `Horizontal`
 * for a row or `WordWrap` for wrapping items. The layout and modifier are applied directly to [AForEachUI].
 * `AUI_FOR(item, range)` takes an item name and a potentially reactive range expression.
 * Its body returns one view per item. The result of `Vertical {} += AUI_FOR(...)` is a typed pointer
 * so you can call `setKeyFunction` on it.
 *
 * Outside a scroll area the list creates every row. Wrap an infinite range such as `ranges::views::ints`
 * in a [aui::ScrollArea] or limit it with `ranges::views::take(n)`. Measurement throws [AException] when
 * a range known to be infinite has no viewport.
 *
 * AForEachUI works on iterator level by design. In fact, any kind of *range* (C++20 ranges/range-v3) can be used,
 * starting from bidirectional containers such as `std::vector` and `std::list`, lazy non-owning dummies like
 * `ranges::views::ints` and even fancy *range* views from `std::ranges::views` or `ranges::views` are acceptable.
 * One-directional containers like `std::queue` or `std::stack` can't be used because they don't implement `begin()` and
 * `end()`. As such, requirements to a *range* are dictated by `ranges::range` concept.
 *
 * - *range* has `.begin()` method or `ranges::begin()` overload defined `auto it = ranges::begin(rng)`
 * - *range* has `.end()` method or `ranges::end()` overload defined `auto it = ranges::end(rng)`
 * - both `begin()` and `end()` return an *iterator*
 * - *iterator* has dereference operator `auto& value = *it`
 * - *iterator* has increment operator `++it`
 *
 * Alternatively, these requirements can be described by a *ranged for loop*: `for (const auto& value : rng) { ... }`.
 *
 * The range's type is erased with runtime-based *range* layer [aui::any_view].
 *
 * [AUI_FOR] can be nested with no restrictions in both directions.
 *
 * ## Examples
 *
 * See examples of [AUI_FOR].
 *
 * ## Lazy Semantics
 *
 * AForEachUI presents all data available. If placed somewhere inside [aui::ScrollArea] (implies
 * [AScrollAreaViewport]), lazy semantics take place. This means that AForEachUI knows scroll position and
 * sliding window size in pixels, making it possible to present a limited set of data that is actually visible, and
 * present data further as soon as the user scrolls down the scroll area.
 *
 * Under the hood, AForEachUI stores a pair of iterators of the passed *range* of presented entries, forming a
 * sliding window subrange. When the user scrolls down the list, both iterators are incremented; when the user scrolls
 * upwards, both iterators are decremented.
 *
 * In this scenario, AForEachUI adds an extra requirement to range's iterator:
 *
 * - *iterator* has decrement operator `--it`
 *
 * If this requirement is not satisfied (case of some `ranges::views`), AForEachUI would not unload old items,
 * unless a [data update event](#AFOREACHUI_UPDATE) occurred.
 *
 * The amount of displayed data is governed by *range* size, [render-to-texture] tile size, the scroll area's
 * viewport size and individual entry size. Optimal frequency of sliding during scroll and window size are determined by
 * AForEachUI. In particular, the sliding is performed once per [render-to-texture] tile is passed.
 *
 *
 * !!! note
 *
 *     During rendering inside a scroll area, the renderer clips visible views more precisely; the goal of lazy semantics
 *     of AForEachUI is to optimize view instantiation and layout processing overhead, as well as *range* views' lazy
 *     semantics, thanks to iterators.
 *
 * ### Scrollbars
 *
 * From perspective of layout, lazy semantics is implemented by careful layout updates driven by scroll area events. If
 * possible, the items that appear far from sliding window are unloaded (views are removed). The new items are loaded
 * (new views are instantiated). To avoid content jittering, scroll position is synced with layout updates within
 * AForEachUI. As such, these hijacking operations may confuse scroll bar.
 *
 * In modern software, especially when it comes to infinite lists in web/mobile applications (i.e., news feed),
 * scrollbar might be completely hidden or significantly transparentized.
 *
 * This optimization gives a severe performance benefit. Despite the fact that there's a complete mess "under the hood"
 * (scrollbar is the only visual confirmation), the scrolled contents appear normal and natural.
 *
 * ![](imgs/edrfgsrgsrg.webp) A lie is going on behind the scenes
 *
 * <!-- aui:parse_tests aui.uitests/tests/UIDeclarativeForTest.cpp -->
 *
 */
template <typename T>
class AForEachUI : public AForEachUIBase, public aui::react::DependencyObserver {
public:
    friend class UIDeclarativeForTest;

    using List = AForEachUIBase::List;
    using ListFactory = std::function<List()>;
    using ViewFactory = std::function<_<AView>(const T& value)>;
    using KeyFunction = std::function<aui::for_each_ui::Key(const T&)>;

    AForEachUI() {}
    ~AForEachUI() override = default;

    template <aui::detail::RangeFactory<T> RangeFactory>
    AForEachUI(RangeFactory&& rangeFactory) {
        this->setModel(std::forward<RangeFactory>(rangeFactory));
    }

    template <aui::detail::RangeFactory<T> RangeFactory>
    void setModel(RangeFactory&& rangeFactory) {
        mListFactory = [this, rangeFactory = std::forward<RangeFactory>(rangeFactory)] {
            ALOG_TRACE("AForEachUIBase") << this << "(" << AReflect::name(this) << ") range expression evaluation";
            aui::react::DependencyObserverScope r(this);
            decltype(auto) rng = rangeFactory();
            if (auto it = ranges::begin(rng); it != ranges::end(rng)) {
                [[maybe_unused]] auto discoverReferencedProperties = *it;
            }
            return rng | ranges::views::transform([this](const T& t) {
                       if (!mKeyFunction) {
                           return AForEachUIBase::Entry { .view = mFactory(t), .id = 0 };
                       }
                       auto key = mKeyFunction(t);
                       // in addition to user-provided hash, strengthen it with byte-level hash.
                       // we need to enforce uniqueness of ranges::view::chunk which stores iterator pair to
                       // generic container. Iterators MUST BE invalidated if we have changed the container.
                       //
                       // see UIDeclarativeForTest.IntGroupingDynamic1 test for more info and reproducer.
                       aui::hash_combine(key, aui::for_each_ui::defaultKey(t));
                       ALOG_TRACE("AForEachUIBase") << this << "(" << AReflect::name(this) << ") (?) Querying cache: " << key;
                       if (mViewsSharedCache) {
                           if (auto c = mViewsSharedCache->contains(key)) {
                               auto view = std::exchange(c->second, nullptr);
                               if (view != nullptr) {
                                   ALOG_TRACE("AForEachUIBase")
                                       << this << "(" << AReflect::name(this) << ") (HIT) Taken view from cache: " << key;
                                   mViewsSharedCache->erase(*c);
                                   return AForEachUIBase::Entry { .view = std::move(view), .id = key };
                               }
                           }
                       }
                       ALOG_TRACE("AForEachUIBase") << this << "(" << AReflect::name(this) << ") (MISS) Instantiating new view: " << key;
                       return AForEachUIBase::Entry { .view = mFactory(t), .id = key };
                   });
        };
    }

    /**
     * @internal
     * @brief Helper function for AUI_FOR
     */
    template <aui::invocable<const T&> ViewFactoryT>
    void setViewFactory(ViewFactoryT&& f) {
        mFactory = std::forward<ViewFactoryT>(f);
        mViewsSharedCache = &VIEWS_SHARED_CACHE<ViewFactoryT>;
        updateUnderlyingModel();
    }

    /**
     * @brief Notifies that range was changed or iterators might have invalidated.
     * @details
     * You do not need to call this manually, AUI_FOR makes all essential connection automatically.
     */
    void invalidate() override {
        ALOG_TRACE("AForEachUIBase") << this << "(" << AReflect::name(this) << ") invalidate";
        updateUnderlyingModel();
    }

    using AViewContainerBase::setLayout;

    /**
     * @brief Sets key function, enabling [view caching](#AFOREACHUI_CACHING).
     * @param keyFunction key function: `function(T) -> std::size_t`.
     */
    void setKeyFunction(KeyFunction keyFunction) noexcept {
        mKeyFunction = std::move(keyFunction);
    }

protected:

    aui::for_each_ui::detail::ViewsSharedCache* getViewsCache() override {
        if (!mKeyFunction) {
            return nullptr;
        }
        return mViewsSharedCache;
    }

private:
    template <typename FactoryTypeTag>
    static aui::for_each_ui::detail::ViewsSharedCache VIEWS_SHARED_CACHE;

    aui::for_each_ui::detail::ViewsSharedCache* mViewsSharedCache = nullptr;
    ListFactory mListFactory;
    ViewFactory mFactory;
    // No implicit key function – caching is disabled unless user sets one explicitly.
    KeyFunction mKeyFunction = nullptr;


    void updateUnderlyingModel() {
        if (!mFactory) {
            return;
        }

        this->setModelImpl(mListFactory());
    }
};

template <typename T>
template <typename FactoryTypeTag>
aui::for_each_ui::detail::ViewsSharedCache AForEachUI<T>::VIEWS_SHARED_CACHE {};

namespace aui::detail {

template < aui::invocable RangeFactory>
auto makeForEach(RangeFactory&& rangeFactory, _unique<ALayout> layout)
    requires requires {
        { rangeFactory() } -> ranges::range;
    }
{
    using ImmediateValueType = decltype([&]() -> decltype(auto) {
        decltype(auto) rng = rangeFactory();
        return *ranges::begin(rng);
    }());

    // | is_reference<ImmediateValueType> | is_const<ImmediateValueType> |   |
    // | -------------------------------- | ---------------------------- | - |
    // | 0                                | 0                            | 1 |
    // | 0                                | 1                            | 1 |
    // | 1                                | 0                            | 0 |
    // | 1                                | 1                            | 1 |
    //
    // This ensures that a borrowed container is constant, and throws a compile-time diagnostics if is not in most
    // scenarios:
    // ```cpp
    // class MyWindow {
    //   void test() {
    //     aui::Vertical {} += AUI_FOR(i, ints) // error; mark ints as const
    //   }
    //   AVector<int> ints = { 1, 2, 3 };
    // };
    // ```
    //
    // The only known case where this check does not work:
    // ```cpp
    // class MyWindow {
    //   void test() {
    //     aui::Vertical {} += AUI_FOR(i, ints | ranges::views::transform([](int i) { return true; })) // bad but compiles
    //   }
    //   AVector<int> ints = { 1, 2, 3 };
    // };
    // ```
    static_assert(!std::is_reference_v<ImmediateValueType> || std::is_const_v<std::remove_reference_t<ImmediateValueType>>,
                  "\n"
                  "====================> AUI_FOR: attempt to use a non-const reference. You can:\n"
                  "====================> (1) transfer ownership of the container to AUI_FOR by referencing a local, or\n"
                  "====================> (2) define your container as const field and manually make sure its lifetime exceeds "
                  "AUI_FOR's, or\n"
                  "====================> (3) wrap your container as AProperty.\n"
                  "====================> Please consult with https://aui-framework.github.io/master/aforeachui/#AFOREACHUI_UPDATE for more info.");

    using T = std::decay_t<ImmediateValueType>;

    auto result = _new<AForEachUI<T>>(std::forward<RangeFactory>(rangeFactory));
    result->setLayout(std::move(layout));
    return result;
}

template <class RangeFactory, class ViewFactory>
struct ForContent {
    RangeFactory range;
    ViewFactory row;
};

template <class RangeFactory>
struct ForRange {
    RangeFactory range;

    template <class ViewFactory>
    auto operator-(ViewFactory row) && {
        return ForContent { std::move(range), std::move(row) };
    }
};
}   // namespace aui::detail

namespace aui {
template <std::derived_from<ALayout> Layout, class RangeFactory, class ViewFactory>
auto operator+=(LayoutView<Layout>&& p, detail::ForContent<RangeFactory, ViewFactory> content) {
    auto list = detail::makeForEach(std::move(content.range), std::make_unique<Layout>());
    list->setViewFactory(std::move(content.row));
    return withModifier(std::move(list), std::move(p.modifier));
}
}   // namespace aui

#define AUI_FOR_EX(value, model, ...)                                      \
    aui::detail::ForRange { [=]() -> decltype(auto) { return (model); } } \
        - [__VA_ARGS__](const auto& value) -> _<AView>

/**
 * @brief ranged-for-loop style wrapped for [AForEachUI].
 * @ingroup useful_macros
 * @details
 * See [AForEachUI]
 * <!-- aui:no_dedicated_page -->
 */
#define AUI_FOR(value, model) AUI_FOR_EX(value, model, =)
