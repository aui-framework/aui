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
/// [colorpicker_example]
#include <AUI/Util/Declarative/Component.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/View/AColorPicker.h>

using namespace ass;
using namespace aui;

class MainWindow : public AWindow {
public:
    MainWindow() : AWindow("Color picker", 600_dp, 300_dp) {
        auto color = _new<AProperty<AColor>>(AColor::RED);
        setContents(
            Vertical {} += {
                GroupBox { .title = Label { .text = "View" } } += {
                    color_picker::ColorView {
                        .modifier = Modifier {} | FixedSize { 40_dp, 20_dp } | Border { 1_px, AColor::BLACK } |
                                    Padding { 2_dp },
                        .color = AUI_REACT(**color),
                    },
                },
                GroupBox { .title = Label { .text = "Sliders RGB" } } += {
                    color_picker::SlidersRGB {
                        .color = AUI_REACT(**color),
                        .onColorChanged = [color](AColor c) { *color = c; },
                    },
                },
            });
    }
};

AUI_ENTRY {
    _new<MainWindow>()->show();
    return 0;
}
/// [colorpicker_example]
