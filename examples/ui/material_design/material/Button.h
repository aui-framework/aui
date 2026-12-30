// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/ASS/Property/Stroke.h>
#include <AUI/ASS/Property/Ripple.h>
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
        auto [modifier, text, style, onClick] = std::move(p);
        auto interactions = _new<AInteractionSource>();
        auto shape = AShapeRoundedRectangle { layout::BUTTON_RADIUS };
        auto ink = style == Style::FILLED ? color::ON_PRIMARY : color::PRIMARY;
        auto padding = style == Style::TEXT ? layout::TEXT_BUTTON_PADDING : layout::BUTTON_PADDING;
        auto face = aui::Modifier {} | Visibility::UNREACHABLE
                    | FixedSize { {}, layout::BUTTON_HEIGHT } | Padding { 0_dp, padding };
        if (style == Style::FILLED) {
            face = face | SolidFill { color::PRIMARY, shape };
        } else if (style == Style::OUTLINED) {
            face = face | Stroke { layout::OUTLINE, color::OUTLINE, shape };
        }
        auto action = aui::Modifier {} | FixedSize { {}, layout::TOUCH_TARGET }
                      | ACursor::POINTER
                      | Clickable { .interactionSource = interactions, .onClick = std::move(onClick) }
                      | Ripple { .color = ink.transparentize(0.84f), .radius = layout::BUTTON_RADIUS };
        return aui::Centered { .modifier = AUI_REACT(action | *modifier) } += {
            aui::Centered {
                .modifier = face | AUI_REACT(SolidFill { stateLayer(ink, *interactions), shape }),
            } += {
                aui::Label {
                    .modifier = textAppearance(typography::LABEL_LARGE, ink),
                    .text = std::move(text),
                },
            },
        };
    }
};
}   // namespace material
