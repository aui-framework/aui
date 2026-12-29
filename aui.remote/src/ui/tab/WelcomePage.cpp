#include "WelcomePage.h"

#include <AUI/Common/AProperty.h>
#include <AUI/Platform/AClipboard.h>
#include <AUI/Platform/AProcess.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ACheckBox.h>
#include <AUI/View/ALabel.h>
#include <AUI/View/AForEachUI.h>
#include <AUI/View/ASpinnerV2.h>

#include "network/Skill.h"

using namespace aui;
using namespace ass;
using namespace aui_remote;

namespace {
_<AView> heading(AString text) { return Label { .modifier = FontSize { 12_pt }, .text = std::move(text) }; }

struct State {
    AProperty<bool> skillInstalled = skill::isInstalled();
    AProperty<AString> skillStatus = "Installs {}"_format(skill::defaultFile());
    std::function<void(AppInfo)> onPair;
    std::function<void(AppInfo)> onOpen;

    void skillToggled(bool wanted) {
        skillInstalled = wanted;
        try {
            if (wanted) {
                skill::install(skill::builtinTemplate(), AProcess::self()->getPathToExecutable());
            } else {
                skill::uninstall();
            }
            skillStatus = "Installs {}"_format(skill::defaultFile());
        } catch (const AException& e) {
            skillStatus = "Can't change the skill: " + e.getMessage();
        }
        // brings the check box back if the change has failed
        skillInstalled = skill::isInstalled();
    }

    _<AView> connectionRow(const ConnectionRow& row) {
        AString text = "Open";
        switch (row.action) {
            case ConnectionRow::Action::PAIR:
                text = "Pair...";
                break;
            case ConnectionRow::Action::CONNECT:
                text = "Connect...";
                break;
            case ConnectionRow::Action::OPEN:
                break;
        }
        return (Horizontal {} +=
                {
                    Label { .modifier = MinSize { 70_dp, 0 }, .text = "Local" },
                    Label { .text = row.app.displayName() },
                    SpacerExpanding {},
                    Button { .onClick =
                                 [this, app = row.app, action = row.action] {
                                     if (action == ConnectionRow::Action::PAIR) {
                                         onPair(app);
                                     } else {
                                         onOpen(app);
                                     }
                                 } } +=
                    {
                        Label { .text = std::move(text) },
                    },
                }) AUI_OVERRIDE_STYLE {
                   LayoutSpacing { 8_dp },
                   Padding { 6_dp, 10_dp },
                   BackgroundSolid { 0x14000000_argb },
                   BorderRadius { 4_dp },
               };
    }
};
}   // namespace

_<AView> welcomePage(
    _<AProperty<AVector<ConnectionRow>>> rows, std::function<void(AppInfo)> onPair,
    std::function<void(AppInfo)> onOpen) {
    auto state = _new<State>();
    state->onPair = std::move(onPair);
    state->onOpen = std::move(onOpen);

    return Centered {} += {
        Vertical { .modifier = Modifier {} | LayoutSpacing { 8_dp } | MinSize { 480_dp, 0 } } += {
            Vertical { .modifier = LayoutSpacing { 2_dp } } +=
            {
                CheckBox { .checked = AUI_REACT(*state->skillInstalled),
                           .onCheckedChange = [state](bool wanted) { state->skillToggled(wanted); } } +=
                {
                    Label { .text = "Allow Claude to use AUI Remote" },
                },
                Label { .modifier = Modifier {} | TextColor { 0xff777777_argb } | Margin { 0, 0, 0, 20_dp },
                        .text = AUI_REACT(*state->skillStatus) },
            },
            heading("Available connections"),
            AUI_DECLARATIVE_FOR(row, **rows, AVerticalLayout) {
                return state->connectionRow(row);
            } AUI_OVERRIDE_STYLE { LayoutSpacing { 4_dp } },
            (Vertical { .modifier = LayoutSpacing { 4_dp } } +=
             {
                 Horizontal { .modifier = LayoutSpacing { 8_dp } } +=
                 {
                     _new<ASpinnerV2>(),
                     Label { .text = "Looking for applications..." },
                 },
                 Label { .text = "Run an application that calls" },
                 Horizontal { .modifier = LayoutSpacing { 8_dp } } +=
                 {
                     Label { .text = "ARemoteDebug::start();" } AUI_OVERRIDE_STYLE { BackgroundSolid { 0x14000000_argb }, Padding { 4_dp } },
                     Button { .onClick = [] { AClipboard::copyToClipboard("ARemoteDebug::start();"); } } +=
                     {
                         Label { .text = "Copy" },
                     },
                 },
                 Label { .text = "and it will show up here." },
             }) AUI_LET {
                    AObject::connect(
                        AUI_REACT((*rows)->empty() ? Visibility::VISIBLE : Visibility::GONE),
                        AUI_SLOT(it)::setVisibility);
                },
        },
    };
}
