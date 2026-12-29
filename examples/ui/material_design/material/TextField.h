// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/Opacity.h>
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
    AString placeholder;

    static _<AViewContainer> render(TextField p) {
        using namespace ass;
        using aui::operator+=;
        using namespace std::chrono_literals;
        auto [modifier, label, text, onTextChanged, inputType, error, placeholder] = std::move(p);
        auto interactions = _new<AInteractionSource>();
        auto progress = aui::animateAsState(
            AUI_REACT(interactions->focused() || !text->empty() ? 1.f : 0.f), aui::Tween { .duration = 150ms });

        // Keep the editable hit area stationary while the label moves over it.
        auto editor = aui::makeView(aui::BasicTextField {
            .modifier = textAppearance(typography::BODY_LARGE) | AbsoluteOffset {} | Expanding {}
                      | Padding { layout::FIELD_LABEL_LINE, 0_dp, 0_dp }
                      | Clickable { .interactionSource = interactions },
            .text = text,
            .onTextChanged = std::move(onTextChanged),
            .textInputType = inputType,
        });
        auto style = aui::Modifier {} | FixedSize { {}, layout::FIELD_HEIGHT }
                   | Padding { layout::FIELD_VERTICAL_INSET, layout::FIELD_HORIZONTAL_INSET }
                   | AUI_REACT(Fill { interactions->focused(), interactions->hovered(), *error });
        _<AView> hint;
        if (!placeholder.empty()) {
            auto base = textStyle(typography::BODY_LARGE, color::ON_SURFACE_VARIANT)
                      | AbsoluteOffset { .y = layout::FIELD_LABEL_LINE } | Expanding {};
            hint = aui::Label {
                .modifier = AUI_REACT(base | Opacity { text->empty() ? std::max(0.f, 2.f * *progress - 1.f) : 0.f }),
                .text = std::move(placeholder),
            };
        }
        auto field = aui::Absolute { .modifier = AUI_REACT(style | *modifier) } += {
            aui::Label {
                .modifier = AUI_REACT(labelStyle(*progress, interactions->focused(), *error)),
                .text = std::move(label),
            },
            hint,
            editor,
        };
        AObject::connect(field->clicked, editor, [target = editor.get()] { target->focus(); });
        return field;
    }

private:
    static aui::Modifier labelStyle(float progress, bool focused, bool error) {
        using namespace ass;
        const auto ink = error ? color::ERROR : focused ? color::PRIMARY : color::ON_SURFACE_VARIANT;
        auto lerp = [progress](AMetric from, AMetric to) { return from * (1.f - progress) + to * progress; };
        constexpr auto from = typography::BODY_LARGE;
        constexpr auto to = typography::BODY_SMALL;
        typography::TextStyle style {
            .size = lerp(from.size, to.size),
            .lineHeight = lerp(from.lineHeight, to.lineHeight),
            .letterSpacing = lerp(from.letterSpacing, to.letterSpacing),
        };
        return textStyle(style, ink) | Expanding { 1, 0 }
             | AbsoluteOffset { .y = lerp(layout::FIELD_VERTICAL_INSET, 0_dp) };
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
