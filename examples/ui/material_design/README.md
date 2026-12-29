# Material Design 3

<!-- aui:example ui -->
Build a workshop signup form with a small Material 3 UI kit. All four components live in project headers,
so you can copy and change them independently of AUI.

![Workshop signup with filled fields, two sessions, a sketch kit option and a live price](imgs/workshop.png)

Choose **Afternoon** to update the time on the poster. Clear **Add a sketch kit** to reduce the price from
$32 to $24. **Clear** empties the form. Click **Reserve spot** to see validation, then enter a name,
press Tab and enter an email address. The confirmation stays in memory. The example sends no data.

## Use the controls in your project

Copy the `material/` directory next to your source file and link `aui::views`. Copy
`assets/material/fonts/` into your project's assets at the same path, including `OFL.txt`,
and call `aui_compile_assets(your_target)` in CMake. Copy `assets/material/check.svg` for the
checkbox. The other three SVGs belong to the workshop poster.

```cpp
#include "material/Button.h"
#include "material/Selection.h"
#include "material/TextField.h"

_<AView> options() {
    using aui::operator+=;
    auto kit = _new<AProperty<bool>>(false);
    auto name = _new<AProperty<AString>>();
    return aui::Vertical {} += {
        material::TextField {
            .label = "Full name",
            .text = AUI_REACT(**name),
            .onTextChanged = [name](AString text) { *name = std::move(text); },
        },
        material::Checkbox {
            .label = "Include a sketch kit",
            .checked = AUI_REACT(**kit),
            .onCheckedChange = [kit](bool checked) { *kit = checked; },
        },
        material::Button {
            .text = "Clear",
            .style = material::Button::Style::OUTLINED,
            .onClick = [name, kit] {
                *kit = false;
                *name = "";
            },
        },
    };
}
```

Set `window->setFocusNextViewOnTab(true)` to move between editors with Tab. Each field wraps a
`BasicTextField`. The label floats above the input while focused or populated. A single property
stores the selected session, so both radio buttons and the poster always show the same choice.

## Give a subtree a content color

`priceSummary` provides `ON_PRIMARY_CONTAINER` once. Both labels read the color through their default
text style. The override ends when the builder returns.

```cpp
using namespace aui;
return material::localContentColor.provide(material::color::ON_PRIMARY_CONTAINER, [] {
    return Label {
        .modifier = material::textStyle(material::typography::HEADLINE_SMALL),
        .text = "$32",
    };
});
```

## Adapt the theme

`material/Theme.h` holds the palette, typography and dimensions. `material::typography` uses points.
Each style specifies the face, size, line height and letter spacing. At the default text scale, 12 pt gives
the 16 dp body size and 10.5 pt gives the 14 dp button label. Use `textStyle` to reserve a line of text
or `textAppearance` when a parent such as a button already determines the height.
`material::layout` uses density-independent pixels. The button's 40 dp face sits inside a 48 dp target.
The checkbox and radio marks both measure 20 dp, with a 40 dp state layer inside a 48 dp target.
The [filled field](https://m3.material.io/components/text-fields/specs) uses 16 dp horizontal
insets and 4 dp top corners. The bottom corners are square. Its underline is 1 dp at rest and
2 dp while focused.

The 56 dp height includes 8 dp above the label, a 16 dp floating label line, a 24 dp input line
and 8 dp below it. An empty, unfocused field centers its label in a 24 dp line. Focus moves the
label from the 28 dp center to the 16 dp center and reduces its type from 12 pt to 9 pt.
One `updateTransition` follows the editor through three states. The empty field centers its label.
Focus raises it over 150 ms and fades in the hint during the second half. Typing hides the hint
immediately. A custom `aui::Layout` places the label and hint independently of the editor, so the
editor keeps its hit area throughout the transition.
A nonempty field keeps the label raised even after focus leaves. The optional `placeholder` is separate
from the label and disappears as soon as the user types. Only its opacity is reactive. The field
updates all three label metrics together so its size, line height and tracking stay in sync.

On Android, the keyboard's **Next** action moves from name to email. **Done** closes the keyboard.
The caption and padding of a button share one click target, so neither takes focus from the editor.

![Focused email field with floating label and placeholder](imgs/focus.png)
For the corresponding Compose defaults see
[TextFieldDefaults](https://github.com/androidx/androidx/blob/androidx-main/compose/material3/material3/src/commonMain/kotlin/androidx/compose/material3/TextFieldDefaults.kt)
and [text field measurements](https://github.com/androidx/androidx/blob/androidx-main/compose/material3/material3/src/commonMain/kotlin/androidx/compose/material3/internal/TextFieldImpl.kt).

The example embeds [Roboto](https://fonts.google.com/specimen/Roboto) locally. Body text, headlines
and text fields use Regular (400). Buttons, the category label and the session title use Medium (500).
Both faces include Cyrillic. The files are the unmodified `android/static/` builds from
[Roboto v3.015](https://github.com/googlefonts/roboto-3-classic/releases/tag/v3.015).
Copyright 2011 The Roboto Project Authors. The [SIL Open Font License 1.1](https://github.com/google/fonts/blob/main/ofl/roboto/OFL.txt)
is bundled with the fonts in `assets/material/fonts/OFL.txt`.

The controls follow the original Material 3 light theme. See Google's
[button](https://material-web.dev/components/button/),
[checkbox](https://material-web.dev/components/checkbox/),
[radio](https://material-web.dev/components/radio/) and
[text field](https://material-web.dev/components/text-field/) references and the
[Material Web design tokens](https://github.com/material-components/material-web/tree/main/tokens/versions/v0_192).
This example covers the variants used in this form.

## Compare the layout with Compose

The reference uses Compose Desktop and Material 3 1.8.2, the same Roboto files and SVGs, and an
816 × 508 dp window. Both implementations explicitly set the text field height to 56 dp. At 150%
scale, the fields start at (642, 168) and (642, 270) px and measure 498 × 84 px each.
The 48 dp selection targets start at y = 426 and 498 px. The button row starts at y = 606 px.

The button labels use Roboto Medium at 14 sp with the default font scale. At 125% the glyphs need
a 17.5 px font. Rounding the size before measuring the string moves the start of the button row
by four pixels. `MaterialDesignTest.ButtonsMatchComposeDesktopWhenMovingBetweenDisplayScales`
checks both widths on the same live window as the scale changes.

| Scale | Clear | Reserve spot |
| --- | ---: | ---: |
| 100% | 82 px | 131 px |
| 125% | 102 px | 164 px |
| 150% | 122 px | 197 px |
| 175% | 143 px | 229 px |
| 200% | 163 px | 262 px |

For a visual check, choose **Afternoon**, uncheck the kit, clear the form and focus the email field.
Then press **Reserve spot** with both fields empty and enter a name and email address. These steps
cover the filled, empty, focused and error states without resizing the form.

Build `aui.example.material_design` with examples enabled. The UI tests use the filter `MaterialDesignTest.*`.
