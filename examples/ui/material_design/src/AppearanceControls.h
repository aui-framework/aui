// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "../material/Button.h"
#include "../material/Selection.h"
#include "../material/Text.h"
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Util/Declarative/Modifiers.h>

namespace workshop {
struct AppearanceSettings {
    AProperty<AOptional<AColorScheme>> scheme;
    AProperty<AOptional<float>> contrast;

    AAppearance appearance() const {
        return {
            .colorScheme = scheme->valueOr([] { return aui::platform::systemAppearance().colorScheme; }),
            .contrast = contrast->valueOr([] { return aui::platform::systemAppearance().contrast; }),
        };
    }

    void followSystem() {
        scheme = std::nullopt;
        contrast = std::nullopt;
    }
};

inline _<AView> appearanceControls(const _<AppearanceSettings>& settings) {
    using namespace aui;
    return Row {
        .modifier = Modifier {} | FillMaxWidth {},
        .horizontalArrangement = Arrangement::spacedBy(24_dp),
        .verticalAlignment = Alignment::CenterVertically,
    } += {
        material::Text { .text = "Appearance", .style = &material::Typography::titleMedium },
        material::Checkbox {
            .label = "Dark theme",
            .checked = AUI_REACT(AApplication::inst().appearance->colorScheme == AColorScheme::DARK),
            .onCheckedChange = [settings](bool dark) {
                settings->scheme = dark ? AColorScheme::DARK : AColorScheme::LIGHT;
            },
        },
        material::Checkbox {
            .label = "High contrast",
            .checked = AUI_REACT(AApplication::inst().appearance->contrast > 0.f),
            .onCheckedChange = [settings](bool high) { settings->contrast = high ? 1.f : 0.f; },
        },
        Spacer { .modifier = Modifier {} | Weight { 1.f } },
        material::TextButton { .onClick = [settings] { settings->followSystem(); } } += {
            material::Text { .text = "Use system settings" },
        },
    };
}
}   // namespace workshop
