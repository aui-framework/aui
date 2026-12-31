// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/ASS/Property/Margin.h>
#include <AUI/ASS/Property/Visibility.h>
#include <AUI/Animator/Transition.h>
#include <AUI/Image/IDrawable.h>
#include <AUI/Render/IRenderer.h>
#include <AUI/Render/RenderHints.h>
#include <cmath>

namespace material {
namespace detail {
inline _<AViewContainer> selectionRow(
    aui::contract::In<aui::Modifier> modifier, AString label, std::function<void()> onClick,
    aui::Modifier::RenderCallback drawMark) {
    using namespace ass;
    using aui::operator+=;
    const ControlInteraction interaction;
    auto mark = aui::Modifier {} | Visibility::UNREACHABLE | FixedSize { layout::STATE_LAYER }
                | Margin { (layout::TOUCH_TARGET - layout::STATE_LAYER) * 0.5f }
                | interaction.indication(color::PRIMARY, layout::STATE_LAYER * 0.5f, Ripple::Origin::CENTER);
    mark.background(std::move(drawMark));
    return aui::Horizontal { .modifier = interaction.action(std::move(modifier), std::move(onClick)) } += {
        aui::View { .modifier = std::move(mark) },
        aui::Label {
            .modifier = textAppearance(typography::BODY_LARGE) | Visibility::UNREACHABLE,
            .text = std::move(label),
        },
    };
}

struct Mark {
    aui::Modifier::RenderCtx ctx;
    float progress;
    const glm::vec2 size = glm::vec2(layout::MARK_SIZE.getValuePx());
    const glm::vec2 origin = (glm::vec2(ctx.size) - size) * 0.5f;
    const ASolidBrush ink { glm::mix(glm::vec4(color::ON_SURFACE_VARIANT), glm::vec4(color::PRIMARY), progress) };

    void radio() const {
        ctx.render.roundedRectangleBorder(ink, origin, size, size.x * 0.5f, layout::ACTIVE_OUTLINE);
        if (progress > 0.f) {
            const auto dot = size * (0.5f * progress);
            ctx.render.roundedRectangle(ink, origin + (size - dot) * 0.5f, dot, dot.x * 0.5f);
        }
    }

    void checkbox(const _<IDrawable>& check, float fraction) const {
        if (progress < 1.f) {
            ctx.render.roundedRectangleBorder(ink, origin, size, layout::CHECKBOX_RADIUS, layout::ACTIVE_OUTLINE);
        }
        if (progress <= 0.f) {
            return;
        }
        RenderHints::PushColor tint(ctx.render);
        ctx.render.setColor(AColor::WHITE.transparentize(1.f - progress));
        ctx.render.roundedRectangle(ink, origin, size, layout::CHECKBOX_RADIUS);
        if (!check || fraction <= 0.f) {
            return;
        }
        ctx.render.setColor(color::ON_PRIMARY.transparentize(1.f - progress));
        auto draw = [&] { check->draw(ctx.render, { .offset = origin, .size = size }); };
        if (fraction >= 1.f) {
            return draw();
        }
        // The check spans x = 4..16 in the 20-unit SVG.
        RenderHints::PushMask mask(ctx.render, [&] {
            const float width = size.x * std::lerp(0.2f, 0.8f, fraction);
            ctx.render.rectangle(ASolidBrush { AColor::WHITE }, origin, { width, size.y });
        });
        draw();
    }
};
}   // namespace detail

struct Checkbox {
    aui::contract::In<aui::Modifier> modifier;
    AString label;
    aui::contract::In<bool> checked;
    std::function<void(bool)> onCheckedChange;

    static _<AViewContainer> render(Checkbox p) {
        using namespace std::chrono_literals;
        const auto checked = std::move(p.checked);
        const auto transition = aui::updateTransition(AUI_REACT(*checked));
        constexpr auto fraction = [](bool on) { return on ? 1.f : 0.f; };
        const auto fill = transition.animate(fraction, [](bool, bool on) {
            return aui::Tween { .duration = on ? 50ms : 100ms };
        });
        const auto stroke = transition.animate(fraction, [](bool, bool on) -> aui::Tween {
            return on ? aui::Tween { .duration = 100ms } : aui::Snap { .delay = 100ms };
        });
        auto toggle = [checked, change = std::move(p.onCheckedChange)] {
            if (change) {
                change(!*checked);
            }
        };
        return detail::selectionRow(
            std::move(p.modifier), std::move(p.label), std::move(toggle),
            [fill, stroke, check = IDrawable::fromUrl(":material/check.svg")](auto ctx) {
                detail::Mark { ctx, *fill }.checkbox(check, *stroke);
            });
    }
};

struct RadioButton {
    aui::contract::In<aui::Modifier> modifier;
    AString label;
    aui::contract::In<bool> selected;
    std::function<void()> onClick;

    static _<AViewContainer> render(RadioButton p) {
        using namespace std::chrono_literals;
        const auto selected = std::move(p.selected);
        const auto dot = aui::animateAsState(AUI_REACT(*selected ? 1.f : 0.f), aui::Tween { .duration = 100ms });
        return detail::selectionRow(
            std::move(p.modifier), std::move(p.label), std::move(p.onClick),
            [dot](auto ctx) { detail::Mark { ctx, *dot }.radio(); });
    }
};
}   // namespace material
