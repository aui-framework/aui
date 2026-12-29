// SPDX-License-Identifier: MPL-2.0
#include "../Button.h"
#include "../ScrollArea.h"
#include "../TextField.h"
#include <AUI/ASS/Property/ATextOverflow.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Opacity.h>
#include <AUI/Platform/AClipboard.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/Entry.h>
#include <AUI/View/ADrawableView.h>
#include <AUI/View/ASpacerExpanding.h>

namespace {
using namespace aui;
using namespace ass;
using namespace my_org::typography;
namespace layout = my_org::layout;
namespace colors = my_org::colors;

constexpr auto DEFAULT_NAME = "Lunar drift";

struct Palette {
    AString name;
    AUrl icon;
    AColor start;
    AColor end;
};

const Palette VIOLET { "Ultraviolet", ":prism/sparkles.svg", colors::VIOLET, colors::MAGENTA };
const Palette SUNSET { "Sunset", ":prism/sun.svg", 0xed386f_rgb, 0xff8437_rgb };
const Palette LAGOON { "Lagoon", ":prism/waves.svg", 0x076bbc_rgb, 0x00b8a1_rgb };

struct State {
    AProperty<AString> name = DEFAULT_NAME;
    AProperty<Palette> palette = VIOLET;
    AProperty<bool> copied = false;
};

AString hex(AColor color) {
    return color.toString().substr(0, 7).uppercase();
}

BackgroundGradientV2 background(const Palette& palette) {
    return BackgroundGradientV2 {
        .gradient = ALinearGradientBrush {
            .colors = { { 0.f, palette.start }, { 1.f, palette.end } },
            .rotation = colors::CARD_ANGLE,
        },
        .shape = AShapeRoundedRectangle { layout::CARD_RADIUS },
    };
}

_<AView> preview(const _<State>& state) {
    const auto width = layout::ART_WIDTH + layout::CARD_PADDING * 2.f;
    return Vertical {
        .modifier = Modifier {} | FixedSize { width, layout::COLUMN_HEIGHT } | Padding { layout::CARD_PADDING }
                    | AUI_REACT(background(*state->palette)),
    } += {
        Label { .modifier = text(CAPTION, AColor::WHITE), .text = "LIVE PREVIEW" },
        SpacerExpanding {},
        Icon { .modifier = FixedSize { layout::ART_WIDTH, layout::ART_HEIGHT }, .url = ":prism/orbit.svg" },
        SpacerExpanding {},
        Label {
            .modifier = text(DISPLAY, AColor::WHITE) | FixedSize { layout::ART_WIDTH, {} } | ATextOverflow::ELLIPSIS,
            .text = AUI_REACT(state->name->empty() ? AString("Untitled") : *state->name),
        },
        Label {
            .modifier = text(DETAIL, AColor::WHITE),
            .text = AUI_REACT("{}    →    {}"_format(hex(state->palette->start), hex(state->palette->end))),
        },
    };
}

_<AView> preset(const _<State>& state, const Palette& palette) {
    auto check = [name = palette.name](const Palette& active) { return Opacity { active.name == name ? 1.f : 0.f }; };
    return my_org::Button {
        .modifier = Expanding { 1, 0 },
        .accent = palette.start,
        .end = palette.end,
        .onClick = [state, palette] {
            state->palette = palette;
            state->copied = false;
        },
    } += {
        Horizontal { .modifier = Modifier {} | Expanding { 1, 0 } | LayoutSpacing { layout::GAP_LARGE } } += {
            Icon { .modifier = FixedSize { layout::ICON_LARGE }, .url = palette.icon },
            Label { .modifier = text(EMPHASIS, AColor::WHITE), .text = palette.name },
            SpacerExpanding {},
            Icon {
                .modifier = AUI_REACT(Modifier {} | FixedSize { layout::ICON_LARGE } | check(*state->palette)),
                .url = ":prism/check.svg",
            },
        },
    };
}

_<AView> editor(const _<State>& state) {
    return Vertical {
        .modifier = Modifier {} | FixedSize { layout::EDITOR_WIDTH, layout::COLUMN_HEIGHT }
                    | LayoutSpacing { layout::GAP },
    } += {
        Label { .modifier = text(BODY), .text = "Gradient name" },
        my_org::TextField {
            .modifier = Expanding { 1, 0 },
            .prefix = "Aa",
            .text = AUI_REACT(*state->name),
            .onTextChanged = [state](AString text) { state->name = std::move(text); },
        },
        SpacerExpanding {},
        Label { .modifier = text(BODY), .text = "Color preset" },
        preset(state, VIOLET),
        preset(state, SUNSET),
        preset(state, LAGOON),
        SpacerExpanding {},
        my_org::Button {
            .modifier = Expanding { 1, 0 },
            .accent = colors::DARK_START,
            .end = colors::DARK_END,
            .onClick = [state] {
                const auto& palette = *state->palette;
                AClipboard::copyToClipboard(
                    "linear-gradient({:.0f}deg, {}, {})"_format(
                        colors::CARD_ANGLE.degrees(), hex(palette.start), hex(palette.end)));
                state->copied = true;
            },
        } += {
            Horizontal { .modifier = LayoutSpacing { layout::GAP } } += {
                Icon { .modifier = FixedSize { layout::ICON }, .url = ":prism/copy.svg" },
                Label {
                    .modifier = text(BODY, AColor::WHITE),
                    .text = AUI_REACT(AString(*state->copied ? "Copied!" : "Copy CSS")),
                },
            },
        },
    };
}

/// [projectButtonUse]
_<AView> resetButton(std::function<void()> reset) {
    using aui::operator+=;
    using namespace my_org;
    return my_org::Button {
        .modifier = ass::MinSize { {}, layout::COMPACT_HEIGHT },
        .accent = colors::NEUTRAL,
        .end = colors::NEUTRAL,
        .onClick = std::move(reset),
    } += {
        aui::Horizontal { .modifier = ass::LayoutSpacing { layout::GAP_SMALL } } += {
            aui::Icon { .modifier = ass::FixedSize { layout::ICON_SMALL }, .url = ":prism/reset.svg" },
            my_org::Label { .modifier = ass::FontSize { typography::SMALL }, .text = "Reset" },
        },
    };
}
/// [projectButtonUse]

_<AView> header(const _<State>& state) {
    return Horizontal { .modifier = Modifier {} | Expanding { 1, 0 } | LayoutSpacing { layout::GAP_LARGE } } += {
        Icon { .modifier = FixedSize { layout::LOGO }, .url = ":prism/logo.svg" },
        my_org::Label { .modifier = text(TITLE), .text = "Prism" },
        Centered {} += {
            my_org::Label {
                .modifier = text(CAPTION, colors::BADGE_TEXT)
                            | Padding { layout::BADGE_VERTICAL, layout::BADGE_HORIZONTAL }
                            | BackgroundSolidV2 { colors::BADGE, AShapeRoundedRectangle { layout::BADGE_RADIUS } },
                .text = "UI KIT",
            },
        },
        SpacerExpanding {},
        resetButton([state] {
            state->palette = VIOLET;
            state->name = DEFAULT_NAME;
            state->copied = false;
        }),
    };
}

_<AView> content() {
    auto state = _new<State>();
    return my_org::ScrollArea {} += {
        my_org::Vertical {
            .modifier = Modifier {} | Padding { layout::SECTION_GAP, layout::PAGE_PADDING, layout::PAGE_PADDING }
                        | LayoutSpacing { layout::SECTION_GAP },
        } += {
            header(state),
            Horizontal { .modifier = LayoutSpacing { layout::COLUMN_GAP } } += {
                preview(state),
                editor(state),
            },
        },
    };
}
}   // namespace

AUI_ENTRY {
    auto window = _new<AWindow>("Prism • Design system", layout::WINDOW_WIDTH, layout::WINDOW_HEIGHT);
    window->setModifier(aui::Modifier {} | ass::Padding { 0 } | ass::BackgroundSolidV2 { colors::CANVAS });
    aui::setContent(*window, content());
    window->show();
    return 0;
}
