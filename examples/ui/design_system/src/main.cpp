// SPDX-License-Identifier: MPL-2.0
#include "../Button.h"
#include "../ScrollArea.h"
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/ASS/Property/LayoutSpacing.h>

AUI_ENTRY {
    auto window = _new<AWindow>("Design system", 400_dp, 180_dp);
    /// [projectButtonUse]
    using aui::operator+=;
    auto count = _new<AProperty<int>>(0);
    auto increment = [count] { *count = **count + 1; };
    aui::setContent(*window, my_org::ScrollArea {} += {
        my_org::Vertical { .modifier = aui::Modifier {} | ass::Padding { 16_dp } | ass::LayoutSpacing { 12_dp } } += {
            aui::Button { .onClick = increment } += {
                my_org::Label { .text = "Standard button" },
            },
            my_org::Button { .accent = 0x86cfb7_rgb, .onClick = increment } += {
                my_org::Label { .text = "Project button" },
            },
            my_org::Label { .text = AUI_REACT("Clicks: {}"_format(**count)) },
        },
    });
    /// [projectButtonUse]
    window->show();
    return 0;
}
