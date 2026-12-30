// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/Animator/Transition.h>
#include <AUI/Util/Declarative/Layout.h>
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
    ATextInputActionIcon inputAction = ATextInputActionIcon::DEFAULT;
    aui::contract::In<bool> error = false;
    AString placeholder;

    static _<AViewContainer> render(TextField p) {
        using namespace ass;
        using aui::operator+=;
        using namespace std::chrono_literals;
        auto [modifier, label, text, onTextChanged, inputType, inputAction, error, placeholder] = std::move(p);
        auto interactions = _new<AInteractionSource>();
        // Keep the editable hit area stationary while the label moves over it.
        auto editor = aui::makeView(aui::BasicTextField {
            .modifier = textAppearance(typography::BODY_LARGE)
                      | Padding { layout::FIELD_LABEL_LINE, 0_dp, 0_dp }
                      | Clickable { .interactionSource = interactions },
            .text = std::move(text),
            .onTextChanged = std::move(onTextChanged),
            .textInputType = inputType,
            .textInputActionIcon = inputAction,
        });
        auto transition = aui::updateTransition(AUI_REACT(
            !editor->empty() ? Phase::FILLED : interactions->focused() ? Phase::FOCUSED : Phase::EMPTY));
        auto progress = transition.animate(
            [](Phase phase) { return phase == Phase::EMPTY ? 0.f : 1.f; }, aui::Tween { .duration = 150ms });

        auto style = aui::Modifier {} | FixedSize { {}, layout::FIELD_HEIGHT }
                   | Padding { layout::FIELD_VERTICAL_INSET, layout::FIELD_HORIZONTAL_INSET }
                   | AUI_REACT(Fill { interactions->focused(), interactions->hovered(), *error });
        _<AView> hint;
        if (!placeholder.empty()) {
            auto opacity = transition.animate(
                [](Phase phase) { return phase == Phase::FOCUSED ? 1.f : 0.f; },
                aui::Tween { .duration = 75ms, .delay = 75ms });
            auto base = textStyle(typography::BODY_LARGE, color::ON_SURFACE_VARIANT);
            hint = aui::Label {
                .modifier = base | AUI_REACT(Opacity { transition.targetState() == Phase::FILLED ? 0.f : *opacity }),
                .text = std::move(placeholder),
            };
        }
        auto field = aui::Layout {
            .modifier = AUI_REACT(style | *modifier),
            .measure = [progress](const aui::MeasureScope& scope) {
                const auto caption = scope.measure(0);
                const auto editor = scope.measure(scope.count() - 1, scope.constraints);
                AOptional<aui::Placeable> hint;
                if (scope.count() == 3) {
                    hint = scope.measure(1);
                }
                return scope.layout(editor.size(), [=](const auto& place) {
                    const auto y = layout::FIELD_VERTICAL_INSET * (1.f - *progress);
                    place(caption, { 0, int(y) });
                    if (hint) {
                        place(*hint, { 0, int(layout::FIELD_LABEL_LINE) });
                    }
                    place(editor);
                });
            },
        } += {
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
    enum class Phase { EMPTY, FOCUSED, FILLED };

    static aui::Modifier labelStyle(float progress, bool focused, bool error) {
        using namespace ass;
        const auto ink = error ? color::ERROR_COLOR : focused ? color::PRIMARY : color::ON_SURFACE_VARIANT;
        auto lerp = [progress](AMetric from, AMetric to) { return from * (1.f - progress) + to * progress; };
        constexpr auto from = typography::BODY_LARGE;
        constexpr auto to = typography::BODY_SMALL;
        typography::TextStyle style {
            .size = lerp(from.size, to.size),
            .lineHeight = lerp(from.lineHeight, to.lineHeight),
            .letterSpacing = lerp(from.letterSpacing, to.letterSpacing),
        };
        return textStyle(style, ink);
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
            auto ink = error ? color::ERROR_COLOR : focused ? color::PRIMARY
                                                      : color::ON_SURFACE_VARIANT;
            float width = focused ? layout::ACTIVE_OUTLINE : layout::OUTLINE;
            ctx.render.rectangle(ASolidBrush { ink }, { 0, size.y - width }, { size.x, width });
        }
    };
};
}   // namespace material
