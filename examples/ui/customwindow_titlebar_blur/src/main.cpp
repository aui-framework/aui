/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "AUI/Platform/AMessageBox.h"
#include "AUI/View/AButton.h"
#include "AUI/View/ASpacerFixed.h"

#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AScrollArea.h>
#include <AUI/View/ATitlebar.h>
#include <AUI/View/ADrawableView.h>

using namespace aui;
using namespace ass;

static AArc<AView> actualContent() {
    auto scrollArea = ScrollArea {} += {
        Centered {} +=
        {
            Icon { .modifier = FixedSize { 1024_dp }, .url = ":logo.svg" },
        },
    };

    // Let the content remain visible underneath the titlebar.
    scrollArea->setExtraStylesheet(AStylesheet {
        {
            c(".scroll-viewport"),
            AOverflow::VISIBLE,
        },
    });
    return scrollArea;
}

AUI_ENTRY {
    auto window = _new<AWindow>(AWindow::Init {
        .title = "Custom window titlebar blur",
        .width = 600_dp,
        .height = 500_dp,
        .decoration = AWindow::Init::DecorationExtended {},
    });
    auto weakWindow = window.weak();
    auto showMessage = [weakWindow] {
        if (auto window = weakWindow.lock()) {
            AMessageBox::show(window.get(), "Test", "Test");
        }
    };
    auto titlebar =
        Titlebar {
            .modifier = Modifier {} | Backdrop { Backdrop::GaussianBlur { 32_dp } } |
                        BackgroundSolidV2 { AColor::WHITE.transparentize(0.5f) },
        } += {
            Horizontal {} +=
            {
                Centered {} +=
                {
                    Button { .onClick = showMessage } +=
                    {
                        Label { .text = "Before" },
                    },
                },
                WindowTitle {},
                Centered {} +=
                {
                    Button { .onClick = showMessage } +=
                    {
                        Label { .text = "After" },
                    },
                },
            },
        };
    auto contentLayer = Vertical { .modifier = Expanding {} } += {
        // Keep the content below the native window controls.
        SpacerFixed {
            .space = AUI_REACT(AMetric(weakWindow.lock()->safeAreaInsets->top, AMetric::T_PX)),
        },
        actualContent(),
    };

    window->setContents(
        Stacked {} += {
            contentLayer,
            Vertical { .modifier = Expanding {} } +=
            {
                titlebar,
                SpacerExpanding {},
            },
        });

    window->show();
    return 0;
}
