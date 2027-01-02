// SPDX-License-Identifier: MPL-2.0
#include "Workshop.h"
#include "PriceSummary.h"
#include "../material/Button.h"
#include "../material/Selection.h"
#include "../material/Text.h"
#include "../material/TextField.h"
#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/View/ADrawableView.h>
#include <AUI/View/AScrollArea.h>
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
#include <AUI/Remote/ARemoteDebug.h>
#endif

namespace {
using namespace aui;
using material::ColorScheme;
using material::MaterialTheme;
using material::Text;
using material::Typography;

constexpr auto CARD_WIDTH = 388_dp;
constexpr auto CARD_HEIGHT = 452_dp;
constexpr auto POSTER_WIDTH = 344_dp;
constexpr auto INSET = 28_dp;
constexpr auto GAP = 12_dp;
constexpr int WORKSHOP_PRICE = 24;
constexpr int KIT_PRICE = 8;

ColorScheme workshopColors() {
    const auto appearance = *AApplication::inst().appearance;
    auto colors = material::colorScheme(appearance);
    // The workshop uses the same custom light surface as its Compose counterpart.
    if (appearance.colorScheme == AColorScheme::LIGHT) {
        colors.surface = 0xfffbfe_rgb;
        colors.surfaceVariant = 0xe6e0e9_rgb;
    }
    return colors;
}

Tween backgroundFade() {
    using namespace std::chrono_literals;
    return { .duration = AApplication::inst().appearance->contrast > 0.f ? 0ms : 150ms };
}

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

    bool nameError() const { return *submitted && name->trim().empty(); }

    bool emailError() const {
        if (!*submitted) {
            return false;
        }
        const auto at = email->find('@');
        return at == AString::NPOS || at == 0 || at + 1 == email->size() || email->contains(' ');
    }

    bool hasErrors() const { return nameError() || emailError(); }
    bool confirmed() const { return *submitted && !hasErrors(); }

    AString status() const {
        if (!*submitted) {
            return "Enter your details";
        }
        if (nameError()) {
            return "Enter your name";
        }
        if (emailError()) {
            return "Check your email address";
        }
        return "Spot reserved";
    }

    AString schedule() const {
        return "Saturday, June 12   •   {}"_format(*session == Session::MORNING ? "10:00 AM" : "2:00 PM");
    }

    AString packageName() const { return *kit ? "Workshop + sketch kit" : "Workshop only"; }
    AString price() const { return "${}"_format(WORKSHOP_PRICE + (*kit ? KIT_PRICE : 0)); }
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
    return Row {
        .horizontalArrangement = Arrangement::spacedBy(GAP),
        .verticalAlignment = Alignment::CenterVertically,
    } += {
        Image { .modifier = Modifier {} | Size { 20_dp }, .url = std::move(icon) },
        Text {
            .text = std::move(text),
            .style = &Typography::bodyLarge,
            .color = &ColorScheme::onSurfaceVariant,
        },
    };
}

_<AView> poster(const _<State>& state) {
    return Column {
        .modifier = Modifier {} | Size { POSTER_WIDTH, CARD_HEIGHT },
        .verticalArrangement = Arrangement::spacedBy(8_dp),
    } += {
        Image { .modifier = Modifier {} | Size { POSTER_WIDTH, 232_dp }, .url = ":material/lake.svg" },
        Text {
            .text = "Outdoor workshop",
            .style = &Typography::labelLarge,
            .color = &ColorScheme::primary,
        },
        Text { .text = "Lakeside sketching", .style = &Typography::headlineLarge },
        detailRow(":material/calendar.svg", AUI_REACT(state->schedule())),
        detailRow(":material/pin.svg", "Willow Lake Park"),
        Spacer { .modifier = Modifier {} | Weight { 1.f } },
        workshop::PriceSummary {
            .modifier = Modifier {} | FillMaxWidth {},
            .caption = AUI_REACT(state->packageName()),
        } += {
            Text { .text = AUI_REACT(state->price()) },
        },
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
    return Column {} += {
        Text { .text = "Session", .style = &Typography::titleMedium },
        Row { .horizontalArrangement = Arrangement::spacedBy(20_dp) } += {
            sessionChoice(state, Session::MORNING, "Morning"),
            sessionChoice(state, Session::AFTERNOON, "Afternoon"),
        },
        material::Checkbox {
            .label = "Add a sketch kit (+${})"_format(KIT_PRICE),
            .checked = AUI_REACT(*state->kit),
            .onCheckedChange = [state](bool checked) {
                state->submitted = false;
                state->kit = checked;
            },
        },
    };
}

_<AView> actions(const _<State>& state) {
    return Row {
        .modifier = Modifier {} | FillMaxWidth {},
        .horizontalArrangement = Arrangement::spacedBy(GAP),
    } += {
        Spacer { .modifier = Modifier {} | Weight { 1.f } },
        material::OutlinedButton { .onClick = [state] { state->reset(); } } += {
            Text { .text = "Clear" },
        },
        material::Button { .onClick = [state] { state->submitted = !state->confirmed(); } } += {
            Text { .text = AUI_REACT(state->action()) },
        },
    };
}

_<AView> form(const _<State>& state) {
    const auto surface = animateAsState(AUI_REACT(AColor(workshopColors().surface)), backgroundFade);
    return Column {
        .modifier = Modifier {} | Size { CARD_WIDTH, CARD_HEIGHT }
            | AUI_REACT(Background { *surface, RoundedCornerShape { 28_dp } }) | Padding { INSET },
        .verticalArrangement = Arrangement::spacedBy(GAP),
    } += {
        Text {
            .text = AUI_REACT(state->status()),
            .style = &Typography::headlineSmall,
            .color = AUI_REACT(state->hasErrors() ? &ColorScheme::error : &ColorScheme::onSurface),
        },
        Spacer { .modifier = Modifier {} | Weight { 1.f } },
        material::TextField {
            .modifier = Modifier {} | FillMaxWidth {},
            .label = Text { .text = "Full name" },
            .value = AUI_REACT(*state->name),
            .onValueChange = [state](AString name) {
                state->submitted = false;
                state->name = std::move(name);
            },
            .inputAction = ATextInputActionIcon::NEXT,
            .isError = AUI_REACT(state->nameError()),
        },
        material::TextField {
            .modifier = Modifier {} | FillMaxWidth {},
            .label = Text { .text = "Email address" },
            .value = AUI_REACT(*state->email),
            .onValueChange = [state](AString email) {
                state->submitted = false;
                state->email = std::move(email);
            },
            .inputType = ATextInputType::EMAIL,
            .inputAction = ATextInputActionIcon::DONE,
            .isError = AUI_REACT(state->emailError()),
            .placeholder = Text { .text = "name@example.com" },
        },
        Spacer { .modifier = Modifier {} | Weight { 1.f } },
        sessionOptions(state),
        Spacer { .modifier = Modifier {} | Weight { 1.f } },
        actions(state),
    };
}

}   // namespace

_<AView> workshop::signup(const _<AppearanceSettings>& settings) {
    auto state = _new<State>();
    return MaterialTheme { .colorScheme = AUI_REACT(workshopColors()) } += {
        ScrollArea {} += {
            Centered {} += {
                Column {
                    .modifier = Modifier {} | Padding { INSET },
                    .verticalArrangement = Arrangement::spacedBy(GAP),
                } += {
                    settings ? appearanceControls(settings) : nullptr,
                    Row { .horizontalArrangement = Arrangement::spacedBy(INSET) } += {
                        poster(state),
                        form(state),
                    },
                },
            },
        },
    };
}

AUI_ENTRY {
#if AUI_DEBUG && __has_include(<AUI/Remote/ARemoteDebug.h>)
    auto debug = ARemoteDebug::start(ARemoteDebug::Options::fromEnvironment());
#endif
    auto settings = _new<workshop::AppearanceSettings>();
    AApplication::inst().appearance = AUI_REACT(settings->appearance());

    const auto width = POSTER_WIDTH + CARD_WIDTH + INSET * 3.f;
    const auto height = CARD_HEIGHT + INSET * 2.f + GAP + material::layout::TOUCH_TARGET;
    auto window = _new<AWindow>("Material 3 • Workshop signup", width, height);
    window->setFocusNextViewOnTab(true);

    const auto colors = MaterialTheme::colors();
    const auto background = aui::animateAsState(AUI_REACT(colors->surfaceContainer), backgroundFade);
    window->setModifier(aui::Modifier {} | aui::Padding { 0_dp } | AUI_REACT(aui::Background { *background }));
    aui::setContent(*window, workshop::signup(settings));
    window->show();
    return 0;
}
