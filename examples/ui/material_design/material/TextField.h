// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Theme.h"
#include <AUI/ASS/Property/Clickable.h>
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
        const auto interactions = _new<AInteractionSource>();
        // Keep the editable hit area stationary while the label moves over it.
        const auto editor = aui::makeView(aui::BasicTextField {
            .modifier = textAppearance(typography::BODY_LARGE) | Padding { layout::FIELD_LABEL_LINE, 0_dp, 0_dp }
                        | Clickable { .interactionSource = interactions },
            .text = std::move(p.text),
            .onTextChanged = std::move(p.onTextChanged),
            .textInputType = p.inputType,
            .textInputActionIcon = p.inputAction,
        });

        const auto error = std::move(p.error);
        const auto transition = aui::updateTransition(AUI_REACT(State {
            .empty = editor->empty(),
            .focused = interactions->focused(),
            .error = *error,
        }));
        const auto motion = aui::Tween { .duration = 150ms };
        const auto lift = transition.animate(&State::labelLift, motion);
        const auto thickness = transition.animate(&State::thickness, motion);
        const auto ink = transition.animate(&State::ink, motion);

        const auto modifier = std::move(p.modifier);
        auto style = aui::Modifier {} | FixedSize { {}, layout::FIELD_HEIGHT }
                     | Padding { layout::FIELD_VERTICAL_INSET, layout::FIELD_HORIZONTAL_INSET };
        style.background([ink, thickness](auto ctx) { drawBackground(ctx, *ink, *thickness); });
        auto field = aui::Layout {
            .modifier = AUI_REACT(style | *modifier),
            .measure = [lift](const auto& scope) { return measure(scope, lift); },
        } += {
            aui::Label {
                .modifier = AUI_REACT(labelStyle(*lift, *ink)),
                .text = std::move(p.label),
            },
            hint(std::move(p.placeholder), transition),
            editor,
        };
        AObject::connect(field->clicked, editor, [&target = *editor] { target.focus(); });
        return field;
    }

private:
    struct State {
        bool empty;
        bool focused;
        bool error;

        bool operator==(const State&) const = default;
        constexpr float labelLift() const { return focused || !empty ? 1.f : 0.f; }
        constexpr float hintOpacity() const { return focused && empty ? 1.f : 0.f; }
        constexpr AMetric thickness() const { return focused ? layout::ACTIVE_OUTLINE : layout::OUTLINE; }
        constexpr AColor ink() const {
            if (error) {
                return color::ERROR_COLOR;
            }
            return focused ? color::PRIMARY : color::ON_SURFACE_VARIANT;
        }
    };

    static _<AView> hint(AString text, const aui::Transition<State>& transition) {
        if (text.empty()) {
            return nullptr;
        }
        using namespace std::chrono_literals;
        const auto opacity = transition.animate(&State::hintOpacity, [](State, State to) {
            const bool entering = to.hintOpacity() > 0.f;
            return aui::Tween {
                .duration = entering ? 83ms : 67ms,
                .delay = entering ? 67ms : 0ms,
                .easing = aui::animation_curves::Linear {},
            };
        });
        return aui::Label {
            .modifier = textStyle(typography::BODY_LARGE, color::ON_SURFACE_VARIANT)
                        | AUI_REACT(ass::Opacity { transition.targetState().empty ? *opacity : 0.f }),
            .text = std::move(text),
        };
    }

    static aui::MeasureResult measure(const aui::MeasureScope& scope, const aui::AnimatedState<float>& lift) {
        const auto caption = scope.measure(0);
        const auto editor = scope.measure(scope.count() - 1, scope.constraints);
        AOptional<aui::Placeable> hint;
        if (scope.count() == 3) {
            hint = scope.measure(1);
        }
        return scope.layout(editor.size(), [=](const auto& place) {
            place(caption, { 0, int(layout::FIELD_VERTICAL_INSET * (1.f - *lift)) });
            if (hint) {
                place(*hint, { 0, int(layout::FIELD_LABEL_LINE) });
            }
            place(editor);
        });
    }

    static aui::Modifier labelStyle(float progress, AColor ink) {
        auto lerp = [progress](AMetric from, AMetric to) { return from * (1.f - progress) + to * progress; };
        constexpr auto from = typography::BODY_LARGE;
        constexpr auto to = typography::BODY_SMALL;
        const typography::TextStyle style {
            .size = lerp(from.size, to.size),
            .lineHeight = lerp(from.lineHeight, to.lineHeight),
            .letterSpacing = lerp(from.letterSpacing, to.letterSpacing),
        };
        return textStyle(style, ink);
    }

    static void drawBackground(aui::Modifier::RenderCtx ctx, AColor ink, float thickness) {
        const auto size = glm::vec2(ctx.size);
        const auto surface = ASolidBrush { color::SURFACE_CONTAINER_HIGHEST };
        const float radius = layout::FIELD_RADIUS;
        ctx.render.roundedRectangle(surface, {}, size, radius);
        ctx.render.rectangle(surface, { 0, size.y - radius }, { size.x, radius });
        ctx.render.rectangle(ASolidBrush { ink }, { 0, size.y - thickness }, { size.x, thickness });
    }
};
}   // namespace material
