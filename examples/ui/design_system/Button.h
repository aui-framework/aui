// SPDX-License-Identifier: MPL-2.0
#pragma once

/// [projectButton]
#include "Theme.h"
#include <AUI/ASS/Property/GradientFill.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Cursor.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/Padding.h>
#include "../material_design/material/Ripple.h"
#include <AUI/Util/Declarative/AInteractionSource.h>
#include <AUI/View/AButton.h>

namespace my_org {
using aui::Label;
using aui::Vertical;

struct Button {
    aui::contract::In<aui::Modifier> modifier;
    AColor accent = colors::VIOLET;
    AColor end = colors::MAGENTA;
    std::function<void()> onClick;

    static _<AViewContainer> render(Button p, aui::Children content = {}) {
        using namespace ass;
        auto button = aui::buttonSurface();
        button->setContents(
            aui::Centered {} += {
                aui::singleContent(std::move(content)),
            });

        auto interactions = _new<AInteractionSource>();
        auto [modifier, start, end, onClick] = std::move(p);
        auto style = Modifier {} | MinSize { {}, layout::BUTTON_HEIGHT }
                     | ACursor::POINTER
                     | Clickable { .interactionSource = interactions, .onClick = std::move(onClick) }
                     | AUI_REACT(gradient(start, end, *interactions))
                     | material::Ripple { .radius = layout::CONTROL_RADIUS }
                     | Padding { layout::CONTROL_PADDING, layout::BUTTON_INSET };
        return aui::withModifier(std::move(button), AUI_REACT(*modifier | style));
    }

private:
    static ass::GradientFill gradient(AColor start, AColor end, const AInteractionSource& interactions) {
        auto tint = [&](AColor color) {
            if (interactions.pressed()) {
                return color.darker(colors::PRESS_SHADE);
            }
            return interactions.hovered() ? color.lighter(colors::HOVER_TINT) : color;
        };
        return {
            .gradient = ALinearGradientBrush {
                .colors = { { 0.f, tint(start) }, { 1.f, tint(end) } },
                .rotation = colors::BUTTON_ANGLE,
            },
            .shape = ass::AShapeRoundedRectangle { layout::CONTROL_RADIUS },
        };
    }
};
}   // namespace my_org
/// [projectButton]
