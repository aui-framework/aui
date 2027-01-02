// SPDX-License-Identifier: MPL-2.0
#pragma once

/// [PriceSummary_component]
#include "../material/Surface.h"
#include "../material/Text.h"
#include <AUI/Util/Declarative/Modifiers.h>

namespace workshop {
using aui::operator+=;

struct PriceSummary {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> caption;
    aui::Children leading;

    static _<AViewContainer> render(PriceSummary p, aui::Children content = {}) {
        using material::ColorScheme;
        auto summary = material::Surface {
            .modifier = std::move(p.modifier),
            .color = &ColorScheme::primaryContainer,
            .shape = aui::RoundedCornerShape { 16_dp },
        } += {
            aui::Row {
                .modifier = aui::Modifier {} | aui::FillMaxWidth {} | aui::Padding { 12_dp, 18_dp },
                .verticalAlignment = aui::Alignment::CenterVertically,
            } += {
                std::move(p.leading),
                material::Text { .text = std::move(p.caption), .style = &material::Typography::bodyMedium },
                aui::Spacer { .modifier = aui::Weight { 1.f } },
                std::move(content),
            },
        };
        material::localTextStyle.provide(*summary, &material::Typography::headlineSmall);
        return summary;
    }
};
}   // namespace workshop
/// [PriceSummary_component]
