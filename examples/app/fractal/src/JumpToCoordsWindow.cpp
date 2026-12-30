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
// Created by alex2772 on 12/10/20.
//

#include <AUI/Layout/AVerticalLayout.h>
#include <AUI/Layout/AAdvancedGridLayout.h>
#include "JumpToCoordsWindow.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/ATextField.h>
#include <AUI/View/AButton.h>
#include <AUI/Platform/AMessageBox.h>

using namespace aui;
using namespace ass;

JumpToCoordsWindow::JumpToCoordsWindow(_<FractalView> fractalView, AWindow* parent)
  : AWindow(Init {
      .title = "Jump to coords",
      .parent = parent ? AOptional<Init::Parent>(Init::Parent { .window = *parent }) : std::nullopt,
      .resizable = false,
    }) {
    auto pos = fractalView->getPlotPosition();
    auto re = makeView(TextField { .text = AString::number(pos.x) });
    auto im = makeView(TextField { .text = AString::number(pos.y) });
    auto scale = makeView(TextField { .text = AString::number(fractalView->getPlotScale()) });

    setContent(
        *this,
        Vertical { .modifier = LayoutSpacing { 4_dp } } += {
          aui::withModifier(aui::form({
            { "Re="_as, re },
            { "Im="_as, im },
            { "Scale="_as, scale },
          }), LayoutSpacing { 4_dp }),
          Horizontal { .modifier = LayoutSpacing { 4_dp } } += {
            SpacerExpanding {},
            Button {
              .onClick = [this, fractalView, re, im, scale] {
                  try {
                      auto dRe = std::stod((*re->text()).toStdString());
                      auto dIm = std::stod((*im->text()).toStdString());
                      auto dScale = std::stod((*scale->text()).toStdString());
                      fractalView->setPlotPositionAndScale(glm::dvec2 { dRe, dIm }, dScale);
                      close();
                  } catch (...) {
                      AMessageBox::show(this, "Error", "Please check your values are valid numbers.");
                  }
              },
              .isDefault = true,
            } += {
              Label { .text = "Jump" },
            },
            Button { .onClick = [this] { close(); } } += {
              Label { .text = "Cancel" },
            },
          },
        });

    pack();
}
