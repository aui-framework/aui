// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include <AUI/ASS/Property/BorderV2.h>
#include <AUI/ASS/Property/Ripple.h>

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
        auto interactions = _new<aui::InteractionSource>();
        auto shape = AShapeRoundedRectangle { layout::BUTTON_RADIUS };
        auto ink = p.style == Style::FILLED ? color::ON_PRIMARY : color::PRIMARY;
        auto padding = p.style == Style::TEXT ? layout::TEXT_BUTTON_PADDING : layout::BUTTON_PADDING;
        auto face = aui::Modifier {} | FixedSize { {}, layout::BUTTON_HEIGHT } | Padding { 0_dp, padding };
        if (p.style == Style::FILLED) {
            face = face | BackgroundSolidV2 { color::PRIMARY, shape };
        } else if (p.style == Style::OUTLINED) {
            face = face | BorderV2 { layout::OUTLINE, color::OUTLINE, shape };
        }
        auto modifier = std::move(p.modifier);
        auto action = aui::Modifier {} | FixedSize { {}, layout::TOUCH_TARGET }
                      | ACursor::POINTER
                      | Clickable { .interactionSource = interactions, .onClick = std::move(p.onClick) }
                      | Ripple { .color = ink.transparentize(0.84f), .radius = layout::BUTTON_RADIUS };
        return aui::Centered { .modifier = AUI_REACT(action | *modifier) } += {
            aui::Centered {
                .modifier = face | AUI_REACT(BackgroundSolidV2 { stateLayer(ink, *interactions), shape }),
            } += {
                aui::Label {
                    .modifier = textStyle(typography::LABEL_LARGE, ink),
                    .text = std::move(p.text),
                },
            },
        };
    }
};
}   // namespace material
