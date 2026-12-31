// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/ASS/Property/LayoutSpacing.h>
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
#include <AUI/Remote/ARemoteDebug.h>
#endif

/// [animatedButton]
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Cursor.h>
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/TextAlign.h>
#include "../../material_design/material/Ripple.h"
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/View/AButton.h>

using namespace aui;
using namespace ass;
using namespace std::chrono_literals;

enum class Mode { READ, EDIT };

struct State {
    AProperty<Mode> mode = Mode::READ;
    AProperty<AString> lastPress = "Press anywhere on a button";
};

_<AView> modeButton(_<State> state, Mode choice, AString text, _<material::RippleState> ripple = nullptr) {
    auto input = _new<AInteractionSource>();
    auto color = animateAsState(AUI_REACT(
        input->pressed() ? 0x392693_rgb :
        input->hovered() ? 0x7756ed_rgb :
        *state->mode == choice ? 0x5c3cdb_rgb : 0x333451_rgb), Tween { .duration = 160ms });
    auto radius = animateAsState(AUI_REACT(*state->mode == choice ? 26_dp : 10_dp),
                                 Spring { .stiffness = 460.f, .dampingRatio = 0.78f });

    auto button = buttonSurface();
    AObject::connect(input->interaction, button, [state, text](const Interaction& event) {
        if (event.type == Interaction::PRESS) {
            state->lastPress = "{} · x {} px, y {} px"_format(text, int(event.position.x), int(event.position.y));
        }
    });
    button->setContents(Centered {} += {
        Label { .modifier = Modifier {} | FontSize { 13_pt } | TextColor { AColor::WHITE }, .text = text },
    });

    return withModifier(button, Modifier {} | MinSize { 136_dp, 52_dp } | ACursor::POINTER
        | Clickable { .interactionSource = input, .onClick = [state, choice] { state->mode = choice; } }
        | AUI_REACT(SolidFill { *color, AShapeRoundedRectangle { *radius } })
        | material::Ripple { .radius = AUI_REACT(*radius), .state = std::move(ripple) });
}
/// [animatedButton]

AUI_ENTRY {
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
    auto debug = ARemoteDebug::start(ARemoteDebug::Options::fromEnvironment());
#endif
    auto window = _new<AWindow>("Animated buttons", 368_dp, 152_dp);
    auto state = _new<State>();
    auto editRipple = _new<material::RippleState>(500ms);
    window->setModifier(SolidFill { 0xf6f6fe_rgb });
    window->setContents(Centered {} += {
        Vertical { .modifier = LayoutSpacing { 16_dp } } += {
            Horizontal { .modifier = LayoutSpacing { 12_dp } } += {
                modeButton(state, Mode::READ, "Read"),
                modeButton(state, Mode::EDIT, "Edit", editRipple),
            },
            Label {
                .modifier = Modifier {} | FontSize { 10.5_pt } | TextColor { 0x575778_rgb } | ATextAlign::CENTER,
                .text = AUI_REACT(state->lastPress),
            },
        },
    });
    window->show();
    return 0;
}
