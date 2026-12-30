// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/Visibility.h>
#include <AUI/Image/IDrawable.h>
#include <AUI/Render/IRenderer.h>
#include <AUI/Render/RenderHints.h>

namespace material {
namespace detail {
struct Mark {
    static constexpr bool IS_BACKGROUND = true;
    enum class Shape {
        CHECKBOX,
        RADIO,
    };
    Shape shape;
    float progress;
    _<IDrawable> check;
    AColor layer;

    void draw(aui::Modifier::RenderCtx ctx) const {
        const auto center = glm::vec2(ctx.size) * 0.5f;
        const auto ink = ASolidBrush { glm::mix(glm::vec4(color::ON_SURFACE_VARIANT), glm::vec4(color::PRIMARY), progress) };
        const auto halo = glm::vec2(layout::STATE_LAYER.getValuePx());
        ctx.render.roundedRectangle(ASolidBrush { layer }, center - halo * 0.5f, halo, halo.x * 0.5f);
        if (shape == Shape::RADIO) {
            const auto size = glm::vec2(layout::RADIO_SIZE.getValuePx());
            ctx.render.roundedRectangleBorder(ink, center - size * 0.5f, size, size.x * 0.5f, layout::ACTIVE_OUTLINE);
            if (progress > 0) {
                const auto dot = size * (0.5f * progress);
                ctx.render.roundedRectangle(ink, center - dot * 0.5f, dot, dot.x * 0.5f);
            }
            return;
        }

        const auto size = glm::vec2(layout::CHECKBOX_SIZE.getValuePx());
        const auto origin = center - size * 0.5f;
        if (progress < 1.f) {
            ctx.render.roundedRectangleBorder(ink, origin, size, layout::CHECKBOX_RADIUS, layout::ACTIVE_OUTLINE);
        }
        if (progress > 0.f) {
            RenderHints::PushColor tint(ctx.render);
            ctx.render.setColor(AColor::WHITE.transparentize(1.f - progress));
            ctx.render.roundedRectangle(ink, origin, size, layout::CHECKBOX_RADIUS);
            ctx.render.setColor(color::ON_PRIMARY.transparentize(1.f - progress));
            if (check) {
                check->draw(ctx.render, { .offset = origin, .size = size });
            }
        }
    }
};

inline _<AViewContainer> selection(
    aui::contract::In<aui::Modifier> modifier, Mark::Shape shape, aui::contract::In<bool> checked,
    AString label, std::function<void()> onClick) {
    using namespace ass;
    using aui::operator+=;
    using namespace std::chrono_literals;
    auto check = shape == Mark::Shape::CHECKBOX ? IDrawable::fromUrl(":material/check.svg") : nullptr;
    auto progress = aui::animateAsState(AUI_REACT(*checked ? 1.f : 0.f), aui::Tween { .duration = 100ms });
    auto interactions = _new<AInteractionSource>();
    auto action = aui::Modifier {} | FixedSize { {}, layout::TOUCH_TARGET }
                  | ACursor::POINTER | Clickable { .interactionSource = interactions, .onClick = std::move(onClick) };
    return aui::Horizontal { .modifier = AUI_REACT(action | *modifier) } += {
        aui::View {
            .modifier = aui::Modifier {} | Visibility::UNREACHABLE | FixedSize { layout::TOUCH_TARGET }
                        | AUI_REACT(Mark { shape, *progress, check, stateLayer(color::PRIMARY, *interactions) }),
        },
        aui::Label {
            .modifier = textAppearance(typography::BODY_LARGE) | Visibility::UNREACHABLE,
            .text = std::move(label),
        },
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
