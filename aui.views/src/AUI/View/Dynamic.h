#pragma once

#include <AUI/Util/ALayoutInflater.h>
#include <AUI/Util/Declarative/Component.h>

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
    contract::In<Modifier> modifier;
    contract::In<_<AView>> content = _<AView> {};

    static _<AViewContainer> render(Dynamic p) {
        auto view = _new<AViewContainer>();
        std::move(p.content).bindTo(view, [&root = *view](const _<AView>& child) {
            ALayoutInflater::inflate(&root, child);
        });
        return aui::withModifier(std::move(view), std::move(p.modifier));
    }
};
/// [Dynamic_component]
}   // namespace aui
