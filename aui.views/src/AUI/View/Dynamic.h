#pragma once

#include <AUI/Util/ALayoutInflater.h>
#include <AUI/Util/Declarative/Component.h>

namespace declarative::experimental {
/**
 * @brief A view that exposes a contract::In<_<AView>> to provide dynamic content.
 *
 * The view simply forwards the provided child view as its content. It can be used in declarative UI to inject
 * arbitrary views at runtime.
 */
class API_AUI_VIEWS Dynamic {
public:
    // Declare contract input for a view
    contract::In<_<AView>> content;

    _<AView> operator()();
};
}   // namespace declarative::experimental

namespace aui {
/**
 * @brief Displays a view supplied by a reactive expression.
 *
 * Copy the component to wrap its current content in project-specific layout or behavior.
 *
 * <!-- aui:component aui.views/src/AUI/View/Dynamic.h Dynamic_component -->
 */
/// [Dynamic_component]
struct Dynamic {
    ModifierArg modifier;
    contract::In<_<AView>> content = _<AView> {};

    static _<AViewContainer> render(Dynamic p) {
        auto view = _new<AViewContainer>();
        std::move(p.content).bindTo(view, [&root = *view](const _<AView>& child) {
            ALayoutInflater::inflate(&root, child);
        });
        std::move(p.modifier).bindTo(AUI_SLOT(view)::setModifier);
        return view;
    }
};
/// [Dynamic_component]
}   // namespace aui
