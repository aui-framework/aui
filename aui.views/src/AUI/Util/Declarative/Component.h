// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Contracts.h>
#include <AUI/Util/Declarative/Modifier.h>

namespace aui {
/**
 * @brief An ordered list of live views. A nested list contributes its children directly to the layout.
 * @details
 * A custom component can place its content between siblings with
 * `Row {} += { leading, std::move(content), trailing, }`. No intermediate view is created.
 */
class Children : public ui_building::ViewGroup {
    using Group = ui_building::ViewGroup;

    template <class T>
    static constexpr bool IS_GROUP = std::derived_from<std::remove_cvref_t<T>, Group>;

public:
    using Group::Group;
    Children() = default;
    Children(Group views) : Group(std::move(views)) {}

    template <class... Items>
        requires (sizeof...(Items) > 1) && (IS_GROUP<Items> || ...) &&
                 ((IS_GROUP<Items> || std::convertible_to<Items, _<AView>>) && ...)
    Children(Items&&... items) {
        auto count = []<class T>(const T& item) -> std::size_t {
            if constexpr (IS_GROUP<T>) {
                return item.size();
            } else {
                return 1;
            }
        };
        reserve((count(items) + ...));
        (*this << ... << std::forward<Items>(items));
    }
};

/** Attach a constant or reactive modifier to a retained view, preserving its concrete type. */
template <std::derived_from<AView> T>
_<T> withModifier(_<T> view, contract::In<Modifier> modifier) {
    AView* target = view.get();
    std::move(modifier).bindTo(target, &AView::setModifier);
    return view;
}

/** An empty surface for drawing or sizing with modifiers. */
struct View {
    contract::In<Modifier> modifier;

    static _<AView> render(View p) {
        return withModifier(_new<AView>(), std::move(p.modifier));
    }
};

namespace detail {
template <class T>
inline constexpr bool RETURNS_VIEW = false;
template <class V>
inline constexpr bool RETURNS_VIEW<_<V>> = std::derived_from<V, AView>;

template <class T, class... Args>
concept StaticRender = requires(T p, Args... args) {
    requires RETURNS_VIEW<decltype(T::render(std::move(p), std::move(args)...))>;
    static_cast<decltype(T::render(std::move(p), std::move(args)...)) (*)(T, Args...)>(&T::render);
};
}   // namespace detail

/** An aggregate describing a view. The framework calls its static render function. */
template <class T>
concept Component = requires(T p) {
    requires std::same_as<decltype(p.modifier), contract::In<Modifier>>;
    requires std::is_aggregate_v<T>;
    requires detail::RETURNS_VIEW<decltype(T::render(std::move(p)))>;
} && (detail::StaticRender<T> || detail::StaticRender<T, Children>);

/** A component whose render function accepts a second, optional list of children. */
template <class T>
concept Container = Component<T> && detail::StaticRender<T, Children>;

namespace detail {
template <class P, class... Args>
auto renderComponent(P&& p, Args&&... args) {
    using T = std::remove_cvref_t<P>;
    auto view = T::render(std::forward<P>(p), std::forward<Args>(args)...);
    static constinit auto name = AClass<T>::name();
    if (view) {
        view->addAssName(name);
    }
    return view;
}
}   // namespace detail

template <class P>
    requires Component<std::remove_cvref_t<P>>
auto makeView(P&& p) {
    return detail::renderComponent(std::forward<P>(p));
}

template <Container P>
auto makeView(P p, Children children) {
    return detail::renderComponent(std::move(p), std::move(children));
}

template <Container P>
    requires(!std::is_lvalue_reference_v<P>)
auto operator+=(P&& p, Children children) {
    return detail::renderComponent(std::move(p), std::move(children));
}

template <class P>
    requires Component<std::remove_cvref_t<P>> && (!not_overloaded_lambda<P>)
struct implicit_shared_ptr_ctor<P> {
    auto operator()(P&& p) { return makeView(std::forward<P>(p)); }
};

template <Component P, class R>
auto operator<<(P&& p, R&& rhs) {
    return makeView(std::move(p)) << std::forward<R>(rhs);
}

template <Component P, class R>
auto operator^(P&& p, R&& rhs) {
    return makeView(std::move(p)) ^ std::forward<R>(rhs);
}

template <Component P, class R>
auto operator&(P&& p, R&& rhs) {
    return makeView(std::move(p)) & std::forward<R>(rhs);
}
}   // namespace aui
