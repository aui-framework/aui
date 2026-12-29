// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/Render/IRenderer.h>
#include <AUI/View/ATextField.h>

namespace material {
struct TextField {
    aui::contract::In<aui::Modifier> modifier;
    AString label;
    aui::contract::In<AString> text;
    std::function<void(AString)> onTextChanged;
    ATextInputType inputType = ATextInputType::DEFAULT;
    aui::contract::In<bool> error = false;

    static _<AViewContainer> render(TextField p) {
        using namespace ass;
        using aui::operator+=;
        auto interactions = _new<aui::InteractionSource>();
        // The editor and label overlap so the entire field remains a hit target.
        // Inside the insets the floating label occupies the first line and the input the second.
        auto editor = aui::makeView(aui::BasicTextField {
            .modifier = textStyle(typography::BODY_LARGE) | Expanding { 1, 1 }
                        | Padding { layout::FIELD_LABEL_LINE, 0_dp, 0_dp }
                        | Clickable { .interactionSource = interactions },
            .text = p.text,
            .onTextChanged = std::move(p.onTextChanged),
            .textInputType = p.inputType,
        });
        auto error = std::move(p.error);
        auto text = std::move(p.text);
        auto modifier = std::move(p.modifier);
        auto style = aui::Modifier {} | FixedSize { {}, layout::FIELD_HEIGHT }
                     | Padding { layout::FIELD_VERTICAL_INSET, layout::FIELD_HORIZONTAL_INSET }
                     | AUI_REACT(Fill { interactions->focused(), interactions->hovered(), *error });
        auto field = aui::Stacked { .modifier = AUI_REACT(style | *modifier) } += {
            aui::Label {
                .modifier = AUI_REACT(labelStyle(interactions->focused(), *error, !text->empty())),
                .text = std::move(p.label),
            },
            editor,
        };
        AObject::connect(field->clicked, editor, [target = editor.get()] { target->focus(); });
        return field;
    }

private:
    static aui::Modifier labelStyle(bool focused, bool error, bool hasText) {
        const auto ink = error ? color::ERROR : focused ? color::PRIMARY
                                                        : color::ON_SURFACE_VARIANT;
        if (hasText || focused) {
            return textStyle(typography::LABEL_MEDIUM, ink) | ass::Expanding { 1, 1 }
                   | ass::Padding { 0_dp, 0_dp, layout::FIELD_INPUT_LINE };
        }
        return textStyle(typography::BODY_LARGE, ink) | ass::Expanding { 1, 1 }
               | ass::Padding { layout::FIELD_LABEL_LINE / 2.f, 0_dp };
    }

    struct Fill {
        static constexpr bool IS_BACKGROUND = true;
        bool focused;
        bool hovered;
        bool error;

        void draw(aui::Modifier::RenderCtx ctx) const {
            auto size = glm::vec2(ctx.size);
            auto background = color::SURFACE_CONTAINER_HIGHEST;
            if (hovered) {
                background = glm::mix(glm::vec4(background), glm::vec4(color::ON_SURFACE), 0.08f);
            }
            auto surface = ASolidBrush { background };
            float radius = layout::FIELD_RADIUS;
            ctx.render.roundedRectangle(surface, {}, size, radius);
            ctx.render.rectangle(surface, { 0, size.y - radius }, { size.x, radius });
            auto ink = error ? color::ERROR : focused ? color::PRIMARY
                                                      : color::ON_SURFACE_VARIANT;
            float width = focused ? layout::ACTIVE_OUTLINE : layout::OUTLINE;
            ctx.render.rectangle(ASolidBrush { ink }, { 0, size.y - width }, { size.x, width });
        }
    };
};
}   // namespace material
