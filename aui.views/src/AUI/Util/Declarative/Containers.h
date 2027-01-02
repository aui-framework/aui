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

#include <AUI/Util/Declarative/Component.h>
#include <AUI/Util/Declarative/Concepts.h>
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/Layout/AAdvancedGridLayout.h>
#include <AUI/View/ALabel.h>
#include <AUI/Layout/AVerticalLayout.h>
#include <AUI/Layout/AHorizontalLayout.h>
#include <AUI/Layout/AStackedLayout.h>
#include <AUI/Layout/AAbsoluteLayout.h>
#include <AUI/Layout/AWordWrappingLayout.h>

namespace aui::ui_building {

namespace detail {
template <typename ViewFactory>
struct view_helper {
public:
    view_helper() {}

    operator View() const { return asViewFactory()->operator()(); }
    operator ViewContainer() const
        requires requires(ViewFactory f) { { f() } -> aui::convertible_to<ViewContainer>; }
    {
        return asViewFactory()->operator()();
    }
    auto operator<<(const AString& assEntry) const { return asViewFactory()->operator()() << assEntry; }
    template <typename T>
    auto operator^(const T& t) const {
        return asViewFactory()->operator()() ^ t;
    }
    template <typename T>
    auto operator+(const T& t) const {
        return asViewFactory()->operator()() + t;
    }

    template <typename T>
    auto operator&(const T& t) const {
        return asViewFactory()->operator()() & t;
    }

    template <typename T>
    auto operator|(const T& t) const {
        return asViewFactory()->operator()() | t;
    }

    template <typename T>
    auto operator^(T&& t) const {
        return asViewFactory()->operator()() ^ std::forward<T>(t);
    }
    template <typename T>
    auto operator&(T&& t) const {
        return asViewFactory()->operator()() & std::forward<T>(t);
    }
    template <typename T>
    auto operator&&(T&& t) const {
        return asViewFactory()->operator()() && std::forward<T>(t);
    }
    template <typename T>
    auto operator+(T&& t) const {
        return asViewFactory()->operator()() + std::forward<T>(t);
    }

    auto operator->() const { return asViewFactory()->operator()(); }

    template <typename SignalField, typename Object, typename Function>
    auto connect(SignalField&& signalField, Object&& object, Function&& function) {
        return asViewFactory()->operator()().connect(
            std::forward<SignalField>(signalField), std::forward<Object>(object), std::forward<Function>(function));
    }

    template <typename SignalField, typename Function>
    auto connect(SignalField&& signalField, Function&& function) {
        return asViewFactory()->operator()().connect(
            std::forward<SignalField>(signalField), std::forward<Function>(function));
    }

private:
    [[nodiscard]] ViewFactory* asViewFactory() const {
        return const_cast<ViewFactory*>(static_cast<const ViewFactory*>(this));
    }
};


template <typename Layout, aui::derived_from<AViewContainer> Container = AViewContainer>
struct layouted_container_factory_impl {
private:
    AVector<View> mViews;

public:
    template <typename... Views>
    layouted_container_factory_impl(Views&&... views) {
        mViews.reserve(sizeof...(views));
        static_assert(
            (LayoutItemAny<Views> && ...),
            "One of the items passed to declarative container is not valid. "
            "Please check your compiler's diagnostics on constraint satisfaction.");
        aui::parameter_pack::for_each(
            [this]<LayoutItemAny Item>(Item&& item) {
                constexpr bool isView = LayoutItemView<Item>;
                constexpr bool isViewGroup = LayoutItemViewGroup<Item>;
                constexpr bool isInvokable = LayoutItemViewFactory<Item>;

                if constexpr (isViewGroup) {
                    auto asViewGroup = ViewGroup(item);
                    mViews << std::move(asViewGroup);
                } else if constexpr (isView) {
                    auto asView = View(item);
                    mViews << std::move(asView);
                } else if constexpr (isInvokable) {
                    mViews << AArc<Item>(std::forward<Item>(item));
                }
            },
            std::forward<Views>(views)...);
    }

    _<Container> operator()() {
        auto c = _new<Container>();
        if constexpr (!std::is_same_v<Layout, std::nullopt_t>) {
            c->setLayout(std::make_unique<Layout>());
        }
        c->setViews(std::move(mViews));
        return c;
    }
};

template <typename Layout, aui::derived_from<AViewContainer> Container = AViewContainer>
struct layouted_container_factory_impl_with_expanding : layouted_container_factory_impl<Layout, Container> {
public:
    using layouted_container_factory_impl<Layout, Container>::layouted_container_factory_impl;

    struct Expanding : view_helper<Expanding>, layouted_container_factory_impl<Layout, Container> {
    public:
        template <typename... Views>
        Expanding(Views&&... views) : layouted_container_factory_impl<Layout, Container>(std::forward<Views>(views)...) {}

        _<Container> operator()() {
            return layouted_container_factory_impl<Layout, Container>::operator()() AUI_LET { it->setExpanding(); };
        }
    };
};

template <typename Layout, aui::derived_from<AViewContainer> Container = AViewContainer>
struct layouted_container_factory
  : view_helper<layouted_container_factory<Layout, Container>>,
    layouted_container_factory_impl_with_expanding<Layout, Container> {
    template <typename... Views>
    layouted_container_factory(Views&&... views)
      : layouted_container_factory_impl_with_expanding<Layout, Container>(std::forward<Views>(views)...) {}
};

}   // namespace detail

/**
 * @brief Declarative view trait.
 */
template <typename View>
struct view : detail::view_helper<view<View>> {
public:
    template <typename... Args>
    view(Args&&... args) : mView(_new<View>(std::forward<Args>(args)...)) {}

    _<View>& operator()() { return mView; }

    operator _<View>&() { return mView; }

private:
    _<View> mView;
};

static_assert(std::is_convertible_v<view<AView>, View>,
              "====================> AUI: declarative view wrapper (declarative::view) must be convertible to _<AView>");


/**
 * @brief Declarative view container trait.
 */
template <typename Layout, aui::derived_from<AViewContainer> Container = AViewContainer>
using view_container_layout = detail::layouted_container_factory<Layout, Container>;

}   // namespace aui::ui_building

namespace declarative {

/**
 * @brief Apply an extra stylesheet to a group of views in the legacy DSL.
 * @ingroup views
 * @details
 * For new components, pass a shared modifier to each view.
 *
 * ```cpp
 * auto red = aui::Modifier {} | ass::SolidFill { 0xff0000_rgb };
 * auto column = aui::Vertical {} += {
 *     aui::Label { .text = "Default label" },
 *     aui::Label { .modifier = red, .text = "Red label" },
 *     aui::Label { .modifier = red, .text = "Another red label" },
 * };
 * ```
 */
struct Style {
public:
    Style(std::initializer_list<Rule> rules) : mStylesheet(_new<AStylesheet>(AStylesheet(rules))) {}

    Style& operator()(AVector<_<AView>> views) {
        for (const auto& view : views) {
            AUI_ASSERTX(view->extraStylesheet() == nullptr, "extra stylesheet already specified");
            view->setExtraStylesheet(mStylesheet);
        }
        mViews = std::move(views);
        return *this;
    }

    operator AVector<_<AView>>() noexcept { return std::move(mViews); }

private:
    _<AStylesheet> mStylesheet;
    AVector<_<AView>> mViews;
};
}   // namespace declarative


#define AUI_DETAIL_BINARY_OP(op)                                                          \
    template <typename Rhs>                                                               \
    auto operator op(aui::ui_building::LayoutItemViewFactory auto&& factory, Rhs&& rhs) { \
        using Result = std::decay_t<decltype(*factory())>;\
        return _<Result>(factory) op std::forward<Rhs>(rhs); \
    }

AUI_DETAIL_BINARY_OP(&) // forwards AUI_OVERRIDE_STYLE
AUI_DETAIL_BINARY_OP(^) // forwards let
AUI_DETAIL_BINARY_OP(<<) // forwards stylesheet name assignment


namespace aui {
template <typename Layout, typename... Args>
inline auto makeContainer(aui::ui_building::ViewGroup views, Args&&... args) {
    auto c = _new<AViewContainer>();
    c->setLayout(std::make_unique<Layout>(std::forward<Args>(args)...));

    c->setViews(std::move(views));

    return c;
}

/** Construct a two-column form from label and field pairs. */
inline auto form(const AVector<std::pair<std::variant<AString, _<AView>>, _<AView>>>& rows) {
    auto view = _new<AViewContainer>();
    view->setLayout(std::make_unique<AAdvancedGridLayout>(2, int(rows.size())));
    view->setExpanding({ 2, 0 });
    for (const auto& [label, field] : rows) {
        if (auto text = std::get_if<AString>(&label)) {
            view->addView(Label { .text = *text });
        } else {
            view->addView(std::get<_<AView>>(label));
        }
        field->setExpanding({ 2, 0 });
        view->addView(field);
    }
    return view;
}
}   // namespace aui

namespace declarative {
/**
 * @brief Places views in a column.
 * <p>
 *  <img width="960" src="https://github.com/aui-framework/aui/raw/master/docs/imgs/vertical.jpg">
 *
 *  <dl>
 *    <dt><b>View:</b> AViewContainer</dt>
 *    <dt><b>Layout manager:</b> AVerticalLayout</dt>
 *  </dl>
 * </p>
 */
using Vertical = aui::ui_building::view_container_layout<AVerticalLayout>;

/**
 * @brief Places views in a row.
 * <p>
 *  <img width="960" src="https://github.com/aui-framework/aui/raw/master/docs/imgs/horizontal.jpg">
 *
 *  <dl>
 *    <dt><b>View:</b> AViewContainer</dt>
 *    <dt><b>Layout manager:</b> AHorizontalLayout</dt>
 *  </dl>
 * </p>
 */
using Horizontal = aui::ui_building::view_container_layout<AHorizontalLayout>;

/**
 * @brief Places views in a stack, centering them.
 * <p>
 *  <img width="960" src="https://github.com/aui-framework/aui/raw/master/docs/imgs/stacked2.jpg">
 *
 *  <dl>
 *    <dt><b>View:</b> AViewContainer</dt>
 *    <dt><b>Layout manager:</b> AStackedLayout</dt>
 *  </dl>
 * </p>
 */
using Stacked = aui::ui_building::view_container_layout<AStackedLayout>;

/**
 * @brief Places views according to specified xy coordinates.
 * <p>
 *  <dl>
 *    <dt><b>View:</b> AViewContainer</dt>
 *    <dt><b>Layout manager:</b> AAbsoluteLayout</dt>
 *  </dl>
 * </p>
 */
using Absolute = aui::ui_building::view_container_layout<AAbsoluteLayout>;

/**
 * Does not actually set the layout. The views' geometry is determined manually.
 * @deprecated Use AAbsoluteLayout instead.
 * <p>
 *  <dl>
 *    <dt><b>View:</b> AViewContainer</dt>
 *    <dt><b>Layout manager:</b> null</dt>
 *  </dl>
 * </p>
 */
using CustomLayout = aui::ui_building::view_container_layout<std::nullopt_t>;

/**
 * <p>
 * <code>Center</code> is an alias to Stacked. When Stacked is used only for centering views, you can use
 * this alias in order to improve understanding of your code.
 * </p>
 */
using Centered = Stacked;
}   // namespace declarative

namespace aui {
/// [LayoutView_component]
template <class Layout>
struct LayoutView {
    contract::In<Modifier> modifier;

    static _<AViewContainer> render(LayoutView p, Children content = {}) {
        auto view = _new<AViewContainer>();
        if constexpr (!std::same_as<Layout, std::nullopt_t>) {
            view->setLayout(std::make_unique<Layout>());
        }
        view->setViews(std::move(content));
        return aui::withModifier(std::move(view), std::move(p.modifier));
    }
};

using Vertical = LayoutView<AVerticalLayout>;
using Horizontal = LayoutView<AHorizontalLayout>;
using Stacked = LayoutView<AStackedLayout>;
using Absolute = LayoutView<AAbsoluteLayout>;
using WordWrap = LayoutView<AWordWrappingLayout>;
using CustomLayout = LayoutView<std::nullopt_t>;
using Centered = Stacked;
/// [LayoutView_component]

/** Main-axis arrangement for a Row or Column. */
struct Arrangement {
    AMetric spacing {};

    /** Place a fixed gap between consecutive children. */
    [[nodiscard]] static constexpr Arrangement spacedBy(AMetric spacing) noexcept { return { spacing }; }
};

/** Cross-axis alignment of a Row or Column. */
namespace Alignment {
inline constexpr auto Top = detail::LinearAlignment::START;
inline constexpr auto CenterVertically = detail::LinearAlignment::CENTER;
inline constexpr auto Bottom = detail::LinearAlignment::END;
inline constexpr auto Start = detail::LinearAlignment::START;
inline constexpr auto CenterHorizontally = detail::LinearAlignment::CENTER;
inline constexpr auto End = detail::LinearAlignment::END;
}   // namespace Alignment

namespace detail {
template <class Layout>
auto linearContainer(contract::In<Modifier> modifier, Arrangement arrangement, LinearAlignment alignment,
                     Children content) {
    auto view = makeContainer<Layout>(std::move(content), alignment);
    auto spacing = Modifier {} | ass::LayoutSpacing { arrangement.spacing };
    std::move(modifier).bindTo(view, [target = view.get(), spacing = std::move(spacing)](Modifier modifier) {
        target->setModifier(spacing | std::move(modifier));
    });
    return view;
}

class SpacerView final : public AView {
public:
    bool consumesClick(const glm::ivec2&) override { return false; }
    bool capturesFocus() override { return handlesNonMouseNavigation(); }
};
}   // namespace detail

/** Place children horizontally with a main-axis arrangement and vertical alignment. */
struct Row {
    contract::In<Modifier> modifier;
    Arrangement horizontalArrangement;
    detail::LinearAlignment verticalAlignment = Alignment::Top;

    static _<AViewContainer> render(Row p, Children content = {}) {
        return detail::linearContainer<AHorizontalLayout>(std::move(p.modifier), p.horizontalArrangement,
                                                          p.verticalAlignment, std::move(content));
    }
};

/** Place children vertically with a main-axis arrangement and horizontal alignment. */
struct Column {
    contract::In<Modifier> modifier;
    Arrangement verticalArrangement;
    detail::LinearAlignment horizontalAlignment = Alignment::Start;

    static _<AViewContainer> render(Column p, Children content = {}) {
        return detail::linearContainer<AVerticalLayout>(std::move(p.modifier), p.verticalArrangement,
                                                        p.horizontalAlignment, std::move(content));
    }
};

/** Empty space whose size or layout weight is specified by its modifier. */
struct Spacer {
    contract::In<Modifier> modifier;

    static _<AView> render(Spacer p) {
        return aui::withModifier(_new<detail::SpacerView>(), std::move(p.modifier));
    }
};

/** Adapt a list to a single content slot without wrapping an explicit child. */
inline _<AView> singleContent(Children content) {
    if (content.size() == 1) {
        return std::move(content.front());
    }
    return makeView(Vertical {}, std::move(content));
}

/** Fill the host with a single root, preserving its layout and modifiers. */
inline void setContent(AViewContainer& host, _<AView> root) {
    if (root) {
        root->setExpanding();
    }
    host.setContents(Stacked {} += {
        std::move(root),
    });
}
}   // namespace aui
