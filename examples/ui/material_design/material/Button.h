// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/ASS/Property/Stroke.h>
#include <AUI/ASS/Property/Visibility.h>

namespace material {
struct Button {
    enum class Style {
        FILLED,
        OUTLINED,
        TEXT,
    };

    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> text;
    Style style = Style::FILLED;
    std::function<void()> onClick;

    static _<AViewContainer> render(Button p) {
        using namespace ass;
        using aui::operator+=;
        const ControlInteraction interaction;
        const auto ink = p.style == Style::FILLED ? color::ON_PRIMARY : color::PRIMARY;
        const auto padding = p.style == Style::TEXT ? layout::TEXT_BUTTON_PADDING : layout::BUTTON_PADDING;
        const auto radius = layout::BUTTON_HEIGHT * 0.5f;
        auto face = aui::Modifier {} | Visibility::UNREACHABLE | FixedSize { {}, layout::BUTTON_HEIGHT }
                    | Padding { 0_dp, padding } | background(p.style, radius)
                    | interaction.indication(ink, radius, Ripple::Origin::PARENT_CONTACT);

        return aui::Centered { .modifier = interaction.action(std::move(p.modifier), std::move(p.onClick)) } += {
            aui::Centered { .modifier = std::move(face) } += {
                aui::Label {
                    .modifier = textAppearance(typography::LABEL_LARGE, ink),
                    .text = std::move(p.text),
                },
            },
        };
    }

private:
    static aui::Modifier background(Style style, AMetric radius) {
        const auto shape = ass::AShapeRoundedRectangle { radius };
        if (style == Style::FILLED) {
            return ass::SolidFill { color::PRIMARY, shape };
        }
        if (style == Style::OUTLINED) {
            return ass::Stroke { layout::OUTLINE, color::OUTLINE, shape };
        }
        return {};
    }
};
}   // namespace material
