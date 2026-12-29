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

//
// Created by alex2772 on 12/9/20.
//

#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/View/ANumberPicker.h>
#include <AUI/View/AButton.h>
#include <AUI/Traits/strings.h>
#include "FractalWindow.h"
#include "FractalView.h"
#include "JumpToCoordsWindow.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/ASS/ASS.h>

using namespace ass;
using namespace aui;

FractalWindow::FractalWindow() : AWindow("Mandelbrot set") {
    setLayout(std::make_unique<AHorizontalLayout>());

    auto centerPosDisplay = makeView(Label {
        .modifier = Modifier {} | BackgroundSolidV2 { 0x80000000_argb } | Padding { 4_dp } |
                    TextColor { 0xffffff_rgb } | FontSize { 11_pt },
        .text = "-",
    });

    auto fractal = _new<FractalView>();
    connect(fractal->centerPosChanged, this, [centerPosDisplay](const glm::dvec2& newPos, double scale) {
        centerPosDisplay->setText("Center position: {} {}, scale: {}"_format(newPos.x, -newPos.y, scale));
    });

    setContent(
        *this,
        Horizontal { .modifier = LayoutSpacing { 4_dp } } += {
          Stacked { .modifier = Expanding {} } += {
            fractal,
            Vertical { .modifier = Expanding {} } += {
              SpacerExpanding {},
              Horizontal {} += {
                SpacerExpanding {},
                centerPosDisplay,
              },
            },
          },
          Vertical { .modifier = LayoutSpacing { 4_dp } } += {
            Button { .onClick = [fractal] { fractal->reset(); } } += {
              Label { .text = "Identity" },
            },
            Button { .onClick = [this, fractal] { _new<JumpToCoordsWindow>(fractal, this)->show(); } } += {
              Label { .text = "Jump to coords..." },
            },
            Label { .text = "Iterations:" },
            _new<ANumberPicker>().connect(
                &ANumberPicker::valueChanged, this, [fractal](int v) { fractal->setIterations(v); }) AUI_LET {
                    it->setMax(1000);
                    it->setValue(350);
                },
          },
        });

    fractal->focus();
}
