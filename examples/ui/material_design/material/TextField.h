// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include "Text.h"
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/Animator/Transition.h>
#include <AUI/Util/Declarative/Layout.h>
#include <AUI/ASS/Property/Opacity.h>
#include <AUI/ASS/Property/Visibility.h>
#include <AUI/Render/IRenderer.h>
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/ASS/Property/Cursor.h>
#include <AUI/View/ATextField.h>

namespace material {
struct TextField {
    aui::contract::In<aui::Modifier> modifier;
    detail::TextSlot label;
    aui::contract::In<AString> value;
    std::function<void(AString)> onValueChange;
    ATextInputType inputType = ATextInputType::DEFAULT;
    ATextInputActionIcon inputAction = ATextInputActionIcon::DEFAULT;
    aui::contract::In<bool> isError = false;
    detail::TextSlot placeholder;
    aui::contract::In<bool> enabled = true;
    aui::contract::In<bool> readOnly = false;
    _<AInteractionSource> interactionSource;

    static _<AViewContainer> render(TextField p) {
        using namespace ass;
        using namespace std::chrono_literals;
        const auto enabled = std::move(p.enabled);
        const auto readOnly = std::move(p.readOnly);
        const auto interactions = p.interactionSource ? std::move(p.interactionSource) : _new<AInteractionSource>();
        auto label = detail::slotView(std::move(p.label));
        auto editor = aui::makeView(aui::BasicTextField {
            .text = std::move(p.value),
            .onTextChanged = std::move(p.onValueChange),
            .textInputType = p.inputType,
            .textInputActionIcon = p.inputAction,
        });
        aui::contract::In<bool>(AUI_REACT(!*readOnly)).bindTo(AUI_SLOT(editor)::setEditable);
        const auto colors = MaterialTheme::colors(*editor);
        const auto typography = MaterialTheme::bindTypography(*editor);
        const bool hasLabel = bool(label);
        // Keep the editable hit area stationary while the label moves over it.
        aui::withModifier(editor, AUI_REACT(
            textAppearance(typography->bodyLarge, *enabled ? colors->onSurface : disabledInk(*colors))
            | ACursor::TEXT | Clickable { .interactionSource = interactions }
            | Padding { hasLabel ? typography->bodySmall.lineHeight : 0_dp, 0_dp, 0_dp }));

        const auto error = std::move(p.isError);
        aui::contract::In<AAbstractTextField::CursorStyle>(AUI_REACT(AAbstractTextField::CursorStyle {
            .color = *error ? colors->error : colors->primary,
            .lineHeight = typography->bodyLarge.lineHeight,
        })).bindTo(AUI_SLOT(editor)::setCursorStyle);
        const auto transition = aui::updateTransition(AUI_REACT(State {
            .empty = editor->empty(),
            .focused = *enabled && interactions->focused(),
            .error = *error,
            .hasLabel = hasLabel,
        }));
        const auto motion = aui::Tween { .duration = 150ms };
        const auto lift = transition.animate(&State::labelLift, motion);
        const auto thickness = transition.animate(&State::thickness, motion);
        const auto weights = transition.animate(&State::inkWeights, motion);
        const auto ink = _new<APropertyPrecomputed<AColor>>(
            AUI_REACT(*enabled ? blendInk(*colors, *weights) : disabledInk(*colors)));

        const auto modifier = std::move(p.modifier);
        const auto defaults = aui::Modifier {} | MinSize { {}, layout::FIELD_HEIGHT };
        auto style = aui::Modifier {};
        style.renderBackground([colors, enabled, ink, thickness](auto ctx) {
            drawBackground(ctx, colors->surfaceContainerHighest, **ink, *enabled ? *thickness : layout::OUTLINE);
        });
        const auto frame = style | aui::Padding { layout::FIELD_VERTICAL_INSET, layout::FIELD_HORIZONTAL_INSET };
        const auto disabled = aui::Modifier {} | Enabled { false };
        auto field = aui::Layout {
            .modifier = AUI_REACT(defaults | *modifier | frame | (*enabled ? aui::Modifier {} : disabled)),
            .measure = [lift, hasLabel, typography](const auto& scope) {
                return measure(scope, lift, hasLabel, *typography);
            },
        } += {
            caption(std::move(label), lift, ink),
            hint(std::move(p.placeholder), transition, enabled),
            editor,
        };
        AObject::connect(field->clicked, editor, [&target = *editor, enabled] {
            if (*enabled && *target.enabled()) {
                target.focus();
            }
        });
        return field;
    }

private:
    static AColor disabledInk(const ColorScheme& colors) {
        return detail::withAlpha(colors.onSurface, detail::DISABLED_CONTENT_OPACITY);
    }

    struct State {
        bool empty;
        bool focused;
        bool error;
        bool hasLabel;

        bool operator==(const State&) const = default;
        constexpr float labelLift() const { return focused || !empty ? 1.f : 0.f; }
        constexpr float hintOpacity() const { return empty && (focused || !hasLabel) ? 1.f : 0.f; }
        constexpr AMetric thickness() const { return focused ? layout::ACTIVE_OUTLINE : layout::OUTLINE; }
        constexpr glm::vec3 inkWeights() const {
            if (error) {
                return { 0.f, 0.f, 1.f };
            }
            return focused ? glm::vec3 { 0.f, 1.f, 0.f } : glm::vec3 { 1.f, 0.f, 0.f };
        }
    };

    static AColor blendInk(const ColorScheme& colors, glm::vec3 weights) {
        return AColor(
            glm::vec4(colors.onSurfaceVariant) * weights.x
            + glm::vec4(colors.primary) * weights.y
            + glm::vec4(colors.error) * weights.z);
    }

    static _<AView> caption(
        _<AView> label, const aui::AnimatedState<float>& lift, _<APropertyPrecomputed<AColor>> ink) {
        if (!label) {
            return nullptr;
        }
        auto container = aui::makeView(aui::Centered { .modifier = Visibility::UNREACHABLE });
        const auto typography = MaterialTheme::bindTypography(*container);
        localTextStyle.provide(*container, _new<APropertyPrecomputed<typography::TextStyle>>(
            AUI_REACT(labelTypography(typography->bodyLarge, typography->bodySmall, *lift))));
        localContentColor.provide(*container, std::move(ink));
        container->addView(std::move(label));
        return container;
    }

    static _<AView> hint(
        detail::TextSlot slot, const aui::Transition<State>& transition, aui::contract::In<bool> enabled) {
        auto content = detail::slotView(std::move(slot));
        if (!content) {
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
        auto container = aui::makeView(aui::Centered {
            .modifier = AUI_REACT(aui::Modifier {} | Visibility::UNREACHABLE
                                  | ass::Opacity { transition.targetState().empty ? *opacity : 0.f }),
        });
        const auto colors = MaterialTheme::colors(*container);
        localTextStyle.provide(*container, &Typography::bodyLarge);
        localContentColor.provide(*container, _new<APropertyPrecomputed<AColor>>(
            AUI_REACT(*enabled ? colors->onSurfaceVariant : disabledInk(*colors))));
        container->addView(std::move(content));
        return container;
    }

    static aui::MeasureResult measure(
        const aui::MeasureScope& scope, const aui::AnimatedState<float>& lift, bool hasLabel,
        const Typography& typography) {
        auto bounds = scope.constraints;
        AOptional<aui::Placeable> caption;
        if (hasLabel) {
            caption = scope.measure(0);
        }
        AOptional<aui::Placeable> hint;
        const auto hintIndex = hasLabel ? 1u : 0u;
        if (scope.count() > hintIndex + 1) {
            hint = scope.measure(hintIndex);
        }
        const auto slotWidth = std::max(caption ? caption->width() : 0, hint ? hint->width() : 0);
        const auto inlineWidth = bounds.isUnlimitedInline() ? slotWidth : std::min(slotWidth, bounds.maxInline);
        bounds.minInline = std::max(bounds.minInline, inlineWidth);
        const auto inset = hasLabel ? int(typography.bodySmall.lineHeight) : 0;
        const auto inputHeight = std::max(int(typography.bodyLarge.lineHeight), hint ? hint->height() : 0);
        const auto preferredHeight = inset + inputHeight;
        const auto blockSize = bounds.isUnlimitedBlock() ? preferredHeight : std::min(preferredHeight, bounds.maxBlock);
        bounds.minBlock = std::max(bounds.minBlock, blockSize);
        const auto editor = scope.measure(scope.count() - 1, bounds);
        return scope.layout(editor.size(), [=](const auto& place) {
            if (caption) {
                const auto center = (editor.height() - caption->height()) / 2;
                place(*caption, { 0, int(center * (1.f - *lift)) });
            }
            if (hint) {
                const auto y = inset + (editor.height() - inset - hint->height()) / 2;
                place(*hint, { 0, y });
            }
            place(editor);
        });
    }

    static typography::TextStyle labelTypography(typography::TextStyle from, typography::TextStyle to, float progress) {
        auto lerp = [progress](AMetric from, AMetric to) { return from * (1.f - progress) + to * progress; };
        return {
            .size = lerp(from.size, to.size),
            .lineHeight = lerp(from.lineHeight, to.lineHeight),
            .letterSpacing = lerp(from.letterSpacing, to.letterSpacing),
            .font = progress < 0.5f ? from.font : to.font,
        };
    }

    static void drawBackground(aui::Modifier::RenderCtx ctx, AColor fill, AColor ink, float thickness) {
        const auto size = glm::vec2(ctx.size);
        const auto surface = ASolidBrush { fill };
        const float radius = layout::FIELD_RADIUS;
        ctx.render.roundedRectangle(surface, {}, size, radius);
        ctx.render.rectangle(surface, { 0, size.y - radius }, { size.x, radius });
        // Anchor the indicator to the last row, including a partially covered pixel at fractional density.
        const auto solid = glm::floor(thickness);
        if (solid > 0) {
            ctx.render.rectangle(ASolidBrush { ink }, { 0, size.y - solid }, { size.x, solid });
        }
        if (solid < thickness) {
            ink.a *= thickness - solid;
            ctx.render.rectangle(ASolidBrush { ink }, { 0, size.y - solid - 1 }, { size.x, 1 });
        }
    }
};
}   // namespace material
