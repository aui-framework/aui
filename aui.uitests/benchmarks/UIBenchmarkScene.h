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

#pragma once

#include "AUI/View/AView.h"
#include "AUI/Util/UIBuildingHelpers.h"
#include "AUI/Util/kAUI.h"
#include "AUI/View/AGroupBox.h"
#include "AUI/View/AButton.h"
#include "AUI/View/ACheckBox.h"
#include "AUI/View/ARadioGroup.h"
#include "AUI/View/ADropdownList.h"
#include "AUI/View/ADragArea.h"
#include "AUI/View/AProgressBar.h"
#include "AUI/View/ACircleProgressBar.h"
#include "AUI/View/ASlider.h"
#include "AUI/View/ANumberPicker.h"
#include "AUI/View/ATextField.h"
#include "AUI/View/ADoubleNumberPicker.h"
#include "AUI/View/AScrollArea.h"
#include "AUI/View/ATextArea.h"

static _<AView> radioButtonsDemo() {
    using namespace aui;
    using namespace ass;
    auto selection = _new<AProperty<int>>(0);
    return Vertical {} += {
        RadioButton { .checked = AUI_REACT(*selection == 0), .onClick = [selection] { *selection = 0; } } +=
        {
          Label { .text = "Radiobutton 1" },
        },
        RadioButton { .checked = AUI_REACT(*selection == 1), .onClick = [selection] { *selection = 1; } } +=
        {
          Label { .text = "Radiobutton 2" },
        },
        RadioButton { .checked = AUI_REACT(*selection == 2), .onClick = [selection] { *selection = 2; } } +=
        {
          Label { .text = "Radiobutton 3" },
        },
        (RadioButton { .checked = AUI_REACT(*selection == 3), .onClick = [selection] { *selection = 3; } } +=
         {
           Label { .text = "Radiobutton 4" },
         }) AUI_LET { it->disable(); },
    };
}


static _<AView> checkBoxesDemo() {
    using namespace aui;
    using namespace ass;
    struct State {
        AProperty<bool> checked1 = false, checked2 = true;
    };
    auto state = _new<State>();
    return Vertical {} += {
        CheckBox {
          .checked = AUI_REACT(state->checked1),
          .onCheckedChange = [state](bool checked) { state->checked1 = checked; } } +=
        {
          Label { .text = "Unchecked checkbox" },
        },
        CheckBox {
          .checked = AUI_REACT(state->checked2),
          .onCheckedChange = [state](bool checked) { state->checked2 = checked; } } +=
        {
          Label { .text = "Checked checkbox" },
        },
        (CheckBox { .checked = AUI_REACT(false) } +=
         {
           Label { .text = "Disabled checkbox" },
         }) AUI_LET { it->disable(); },
    };
}

static _<AView> uiBenchmarkScene() {
    using namespace aui;
    using namespace ass;

    return Horizontal {} += {
        Vertical {} +=
        {
          // buttons
          GroupBox { .title = Label { .text = "Buttons" } } +=
          {
            Vertical {} += {
              _new<AButton>("Common button"),
              _new<AButton>("Default button") AUI_LET { it->setDefault(); },
              _new<AButton>("Disabled button") AUI_LET { it->setDisabled(); },
              Button {} +=
              {
                Label { .text = "Button with icon" },
              },
            },
          },

          // checkboxes
          GroupBox { .title = Label { .text = "Checkboxes" } } +=
          {
            checkBoxesDemo(),
          },

          // radiobuttons
          GroupBox { .title = Label { .text = "Radiobuttons" } } +=
          {
            radioButtonsDemo(),
          },

          // comboboxes
          GroupBox { .title = Label { .text = "Comboboxes" } } +=
          {
            Vertical {} +=
            {
              _new<ADropdownList>(AListModel<AString>::make({
                "Combobox 1",
                "Combobox 2",
                "Combobox 3",
                "Combobox 4",
                "Combobox 5",
                "Combobox 6",
              })),
              _new<ADropdownList>(AListModel<AString>::make({ "Disabled dropdown" })) AUI_LET { it->setDisabled(); },
            },
          },
          (GroupBox { .title = Label { .text = "Drag area" } } +=
           {
             _new<ADragArea>() AUI_LET {
                     it AUI_OVERRIDE_STYLE {
                         MinSize { 100_dp },
                         Border { 1_px, 0x0_rgb },
                     };
                     it->addView(ADragArea::convertToDraggable(_new<AButton>("Drag me!"), false));
                 },
           }) AUI_OVERRIDE_STYLE { Expanding {} },
        },
        Vertical {} +=
        {
          GroupBox { .title = Label { .text = "Window factory" } } +=
          {
            Vertical {} +=
            {
              // CheckBoxWrapper { Label { "Resizeable" } }, TODO
              _new<AButton>("Show window"),
              _new<AButton>("Show window without caption"),
              _new<AButton>("Show window custom caption"),
              _new<AButton>("Close all windows"),
            },
          },

          GroupBox { .title = Label { .text = "System dialog" } } +=
          {
            Vertical {} +=
            {
              _new<AButton>("Show file chooser"),
              _new<AButton>("Show folder chooser"),
              _new<AButton>("Message box"),
              _new<AButton>("Cause assertion fail"),
              _new<AButton>("Cause hang"),
              _new<AButton>("Cause access violation"),
            },
          },
        },
        Vertical { .modifier = ass::Expanding {} } +=
        {
          // fields
          GroupBox { .title = Label { .text = "Progressbar" } } +=
          {
            Vertical {} +=
            {
              _new<AProgressBar>(),
              _new<ACircleProgressBar>(),
            },
          },
          GroupBox { .title = Label { .text = "Scaling factor" } } +=
          {
            Horizontal {} +=
            {
              _new<ANumberPicker>(),
              Label { .text = "x0.25" },
            },
          },
          GroupBox { .title = Label { .text = "Fields" } } +=
          {
            Vertical { .modifier = ass::Expanding {} } += {
              Label { .text = "Text field" },
              _new<ATextField>() AUI_LET { it->focus(); },
              Label { .text = "Number picker" },
              _new<ANumberPicker>(),
              _new<ADoubleNumberPicker>(),
              Label { .text = "Text area" },
              (ScrollArea {} +=
               {
                 _new<ATextArea>(
                     "AUI Framework - Declarative UI toolkit for modern C++20\n"
                     "Copyright (C) 2020-2025 Alex2772 and Contributors\n"
                     "\n"
                     "SPDX-License-Identifier: MPL-2.0\n"
                     "\n"
                     "This Source Code Form is subject to the terms of the Mozilla "
                     "Public License, v. 2.0. If a copy of the MPL was not distributed with this "
                     "file, You can obtain one at http://mozilla.org/MPL/2.0/."),
               }) << ".input-field" AUI_LET { it->setExpanding(); },
            },
          },
        },
    };
}