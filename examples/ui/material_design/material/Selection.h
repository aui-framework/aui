// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/Render/IRenderer.h>

namespace material {
namespace detail {
struct Mark {
    static constexpr bool IS_BACKGROUND = true;
    enum class Shape {
        CHECKBOX,
        RADIO,
    };
    Shape shape;
    bool checked;
    AColor layer;

    void draw(aui::Modifier::RenderCtx ctx) const {
        const auto center = glm::vec2(ctx.size) * 0.5f;
        const auto ink = ASolidBrush { checked ? color::PRIMARY : color::ON_SURFACE_VARIANT };
        const auto halo = glm::vec2(layout::STATE_LAYER.getValuePx());
        ctx.render.roundedRectangle(ASolidBrush { layer }, center - halo * 0.5f, halo, halo.x * 0.5f);
        if (shape == Shape::RADIO) {
            const auto size = glm::vec2(layout::RADIO_SIZE.getValuePx());
            ctx.render.roundedRectangleBorder(ink, center - size * 0.5f, size, size.x * 0.5f, layout::ACTIVE_OUTLINE);
            if (checked) {
                ctx.render.roundedRectangle(ink, center - size * 0.25f, size * 0.5f, size.x * 0.25f);
            }
            return;
        }

        const auto size = glm::vec2(layout::CHECKBOX_SIZE.getValuePx());
        const auto origin = center - size * 0.5f;
        if (!checked) {
            ctx.render.roundedRectangleBorder(ink, origin, size, layout::CHECKBOX_RADIUS, layout::ACTIVE_OUTLINE);
            return;
        }
        ctx.render.roundedRectangle(ink, origin, size, layout::CHECKBOX_RADIUS);
        glm::vec2 tick[] {
            origin + glm::vec2 { 3_dp, 9_dp },
            origin + glm::vec2 { 7_dp, 13_dp },
            origin + glm::vec2 { 15_dp, 5_dp },
        };
        ctx.render.lines(ASolidBrush { color::ON_PRIMARY }, tick, ABorderStyle::Solid {}, 2_dp);
    }
};

inline _<AViewContainer> selection(
    aui::contract::In<aui::Modifier> modifier, Mark::Shape shape, aui::contract::In<bool> checked,
    AString label, std::function<void()> onClick) {
    using namespace ass;
    using aui::operator+=;
    auto interactions = _new<aui::InteractionSource>();
    auto action = aui::Modifier {} | FixedSize { {}, layout::TOUCH_TARGET }
                  | ACursor::POINTER | Clickable { .interactionSource = interactions, .onClick = std::move(onClick) };
    return aui::Horizontal { .modifier = AUI_REACT(action | *modifier) } += {
        aui::Centered {
            .modifier = aui::Modifier {} | FixedSize { layout::TOUCH_TARGET }
                        | AUI_REACT(Mark { shape, *checked, stateLayer(color::PRIMARY, *interactions) }),
        } += {},
        aui::Label { .modifier = textStyle(typography::BODY_LARGE), .text = std::move(label) },
    };
}
}   // namespace detail

struct Checkbox {
    aui::contract::In<aui::Modifier> modifier;
    AString label;
    aui::contract::In<bool> checked;
    std::function<void(bool)> onCheckedChange;

    static _<AViewContainer> render(Checkbox p) {
        auto toggle = [checked = p.checked, change = std::move(p.onCheckedChange)] {
            if (change) {
                change(!*checked);
            }
        };
        return detail::selection(
            std::move(p.modifier), detail::Mark::Shape::CHECKBOX, std::move(p.checked),
            std::move(p.label), std::move(toggle));
    }
};

struct RadioButton {
    aui::contract::In<aui::Modifier> modifier;
    AString label;
    aui::contract::In<bool> selected;
    std::function<void()> onClick;

    static _<AViewContainer> render(RadioButton p) {
        return detail::selection(
            std::move(p.modifier), detail::Mark::Shape::RADIO, std::move(p.selected),
            std::move(p.label), std::move(p.onClick));
    }
};
}   // namespace material
