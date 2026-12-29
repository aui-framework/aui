// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Contracts.h>
#include <AUI/Util/Declarative/Modifier.h>
#include <initializer_list>

namespace aui {
using ass::Modifier;
using Children = ui_building::ViewGroup;

/** A single style property, a modifier chain or a reactive expression returning a chain. */
struct ModifierArg : contract::In<Modifier> {
    using contract::In<Modifier>::In;
    ModifierArg() : contract::In<Modifier>(Modifier {}) {}

    template <class Property>
        requires requires(Modifier m, Property p) {
            { std::move(m) | std::move(p) } -> std::same_as<Modifier>;
        }
    ModifierArg(Property property) : contract::In<Modifier>(Modifier {} | std::move(property)) {}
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
    requires std::same_as<decltype(p.modifier), ModifierArg>;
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
auto operator+=(P&& p, std::initializer_list<_<AView>> children) {
    return detail::renderComponent(std::move(p), Children(children));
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
