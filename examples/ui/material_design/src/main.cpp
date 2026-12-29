// SPDX-License-Identifier: MPL-2.0
#include "../material/Button.h"
#include "../material/Selection.h"
#include "../material/TextField.h"
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/Entry.h>
#include <AUI/View/ADrawableView.h>
#include <AUI/View/ASpacerExpanding.h>
#include <AUI/View/AScrollArea.h>
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
#include <AUI/Remote/ARemoteDebug.h>
#endif

namespace {
using namespace aui;
using namespace ass;
using material::textAppearance;
using material::textStyle;
namespace layout = material::layout;
namespace color = material::color;
namespace type = material::typography;

enum class Session {
    MORNING,
    AFTERNOON,
};

struct State {
    AProperty<AString> name = "Maya Chen";
    AProperty<AString> email = "maya@example.com";
    AProperty<Session> session = Session::MORNING;
    AProperty<bool> kit = true;
    AProperty<bool> submitted = false;

    bool missingName() const { return name->trim().empty(); }

    bool missingEmail() const {
        auto at = email->find('@');
        return at == AString::NPOS || at == 0 || at + 1 == email->size() || email->contains(' ');
    }

    bool confirmed() const { return *submitted && !missingName() && !missingEmail(); }

    AString status() const {
        if (!*submitted) {
            return "Enter your details";
        }
        if (missingName()) {
            return "Enter your name";
        }
        if (missingEmail()) {
            return "Check your email address";
        }
        return "Spot reserved";
    }

    AString schedule() const {
        return *session == Session::MORNING ? "Saturday, June 12   •   10:00 AM" : "Saturday, June 12   •   2:00 PM";
    }

    AColor statusColor() const { return *submitted && !confirmed() ? color::ERROR_COLOR : color::ON_SURFACE; }

    AString packageName() const { return *kit ? "Workshop + sketch kit" : "Workshop only"; }
    AString price() const { return *kit ? "$32" : "$24"; }
    AString action() const { return confirmed() ? "Edit details" : "Reserve spot"; }

    void reset() {
        submitted = false;
        name = "";
        email = "";
        session = Session::MORNING;
        kit = false;
    }
};

_<AView> detailRow(AUrl icon, contract::In<AString> text) {
    return Horizontal { .modifier = LayoutSpacing { layout::GAP } } += {
        Icon { .modifier = FixedSize { layout::ICON_SIZE }, .url = std::move(icon) },
        Label { .modifier = textStyle(type::BODY_LARGE, color::ON_SURFACE_VARIANT), .text = std::move(text) },
    };
}

_<AView> priceSummary(const _<State>& state) {
    return material::localContentColor.provide(color::ON_PRIMARY_CONTAINER, [&] {
        auto price = SolidFill { color::PRIMARY_CONTAINER, AShapeRoundedRectangle { layout::PRICE_RADIUS } };
        return Horizontal {
            .modifier = Modifier {} | Padding { layout::GAP, layout::PRICE_INSET } | Expanding { 1, 0 } | price,
        } += {
            Label {
                .modifier = textAppearance(type::BODY_MEDIUM),
                .text = AUI_REACT(state->packageName()),
            },
            SpacerExpanding {},
            Label {
                .modifier = textStyle(type::HEADLINE_SMALL),
                .text = AUI_REACT(state->price()),
            },
        };
    });
}

_<AView> poster(const _<State>& state) {
    return Vertical {
        .modifier = Modifier {} | FixedSize { layout::POSTER_WIDTH, layout::CARD_HEIGHT }
                    | LayoutSpacing { layout::POSTER_GAP },
    } += {
        Icon { .modifier = FixedSize { layout::POSTER_WIDTH, layout::IMAGE_HEIGHT }, .url = ":material/lake.svg" },
        Label {
            .modifier = textStyle(type::LABEL_LARGE, color::PRIMARY),
            .text = "Outdoor workshop",
        },
        Label { .modifier = textStyle(type::HEADLINE_LARGE), .text = "Lakeside sketching" },
        detailRow(":material/calendar.svg", AUI_REACT(state->schedule())),
        detailRow(":material/pin.svg", "Willow Lake Park"),
        SpacerExpanding {},
        priceSummary(state),
    };
}

material::RadioButton sessionChoice(const _<State>& state, Session session, AString label) {
    return {
        .label = std::move(label),
        .selected = AUI_REACT(*state->session == session),
        .onClick = [state, session] {
            state->submitted = false;
            state->session = session;
        },
    };
}

_<AView> sessionOptions(const _<State>& state) {
    return Vertical {} += {
        Label { .modifier = textStyle(type::TITLE_MEDIUM), .text = "Session" },
        Horizontal { .modifier = LayoutSpacing { layout::SESSION_GAP } } += {
            sessionChoice(state, Session::MORNING, "Morning"),
            sessionChoice(state, Session::AFTERNOON, "Afternoon"),
        },
        material::Checkbox {
            .label = "Add a sketch kit (+$8)",
            .checked = AUI_REACT(*state->kit),
            .onCheckedChange = [state](bool checked) {
                state->submitted = false;
                state->kit = checked;
            },
        },
    };
}

_<AView> actions(const _<State>& state) {
    return Horizontal { .modifier = Modifier {} | Expanding { 1, 0 } | LayoutSpacing { layout::GAP } } += {
        SpacerExpanding {},
        material::Button {
            .text = "Clear",
            .style = material::Button::Style::OUTLINED,
            .onClick = [state] { state->reset(); },
        },
        material::Button {
            .text = AUI_REACT(state->action()),
            .onClick = [state] { state->submitted = !state->confirmed(); },
        },
    };
}

_<AView> form(const _<State>& state) {
    return Vertical {
        .modifier = Modifier {} | FixedSize { layout::CARD_WIDTH, layout::CARD_HEIGHT }
                    | Padding { layout::CARD_INSET } | LayoutSpacing { layout::GAP }
                    | SolidFill { color::SURFACE, AShapeRoundedRectangle { layout::CARD_RADIUS } },
    } += {
        Label {
            .modifier = AUI_REACT(textStyle(type::HEADLINE_SMALL, state->statusColor())),
            .text = AUI_REACT(state->status()),
        },
        SpacerExpanding {},
        material::TextField {
            .label = "Full name",
            .text = AUI_REACT(*state->name),
            .onTextChanged = [state](AString name) {
                state->submitted = false;
                state->name = std::move(name);
            },
            .inputAction = ATextInputActionIcon::NEXT,
            .error = AUI_REACT(*state->submitted && state->missingName()),
        },
        material::TextField {
            .label = "Email address",
            .text = AUI_REACT(*state->email),
            .onTextChanged = [state](AString email) {
                state->submitted = false;
                state->email = std::move(email);
            },
            .inputType = ATextInputType::EMAIL,
            .inputAction = ATextInputActionIcon::DONE,
            .error = AUI_REACT(*state->submitted && state->missingEmail()),
            .placeholder = "name@example.com",
        },
        SpacerExpanding {},
        sessionOptions(state),
        SpacerExpanding {},
        actions(state),
    };
}

_<AView> content() {
    auto state = _new<State>();
    return ScrollArea {} += {
        Centered {} += {
            Horizontal {
                .modifier = Modifier {} | Padding { layout::CARD_INSET } | LayoutSpacing { layout::CARD_INSET },
            } += {
                poster(state),
                form(state),
            },
        },
    };
}
}   // namespace

AUI_ENTRY {
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
    auto debug = ARemoteDebug::start(ARemoteDebug::Options::fromEnvironment());
#endif
    auto window = _new<AWindow>("Material 3 • Workshop signup", layout::WINDOW_WIDTH, layout::WINDOW_HEIGHT);
    window->setFocusNextViewOnTab(true);
    window->setModifier(aui::Modifier {} | ass::Padding { 0_dp } | ass::SolidFill { color::SURFACE_CONTAINER });
    aui::setContent(*window, content());
    window->show();
    return 0;
}
