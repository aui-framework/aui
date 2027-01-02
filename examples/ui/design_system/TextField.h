#pragma once
// SPDX-License-Identifier: MPL-2.0

/// [projectTextField]
#include "Theme.h"
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/Stroke.h>
#include <AUI/ASS/Property/Expanding.h>
#include <AUI/ASS/Property/VerticalAlign.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/View/ATextField.h>

namespace my_org {
struct TextField {
    aui::contract::In<aui::Modifier> modifier;
    AString prefix;
    aui::contract::In<AString> text = AString {};
    std::function<void(AString)> onTextChanged;

    static _<AViewContainer> render(TextField p) {
        using namespace ass;
        auto editor = aui::makeView(aui::BasicTextField {
            .modifier = typography::text(typography::BODY, colors::FIELD_TEXT)
                        | Expanding { 1, 0 } | VerticalAlign::MIDDLE,
            .text = std::move(p.text),
            .onTextChanged = std::move(p.onTextChanged),
        });
        auto modifier = std::move(p.modifier);
        auto shape = AShapeRoundedRectangle { layout::CONTROL_RADIUS };
        auto focused = _new<AProperty<bool>>(false);
        AObject::connect(editor->focusState, AUI_SLOT(focused)::setValue);
        auto style = aui::Modifier {}
                     | LayoutSpacing { layout::FIELD_GAP } | MinSize { {}, layout::FIELD_HEIGHT }
                     | SolidFill { AColor::WHITE, shape }
                     | AUI_REACT(Stroke { layout::OUTLINE, **focused ? colors::FOCUS : colors::OUTLINE, shape })
                     | Padding { layout::CONTROL_PADDING, layout::FIELD_INSET };
        auto frame = aui::Horizontal {
            .modifier = AUI_REACT(*modifier | style),
        } += {
            aui::Label {
                .modifier = typography::text(typography::EMPHASIS, colors::PREFIX),
                .text = std::move(p.prefix),
            },
            editor,
        };
        AObject::connect(frame->clicked, editor, [target = editor.get()] { target->focus(); });
        return frame;
    }
};
}   // namespace my_org
/// [projectTextField]
