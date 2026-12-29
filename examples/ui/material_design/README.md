# Material Design 3

<!-- aui:example ui -->
Build a workshop signup form with a small Material 3 UI kit. All four components live in project headers,
so you can copy and change them independently of AUI.

![Workshop signup with filled fields, two sessions, a sketch kit option and a live price](imgs/workshop.png)

Choose **Afternoon** to update the time on the poster. Clear **Add a sketch kit** to reduce the price from
$32 to $24. **Clear** empties the form. Click **Reserve spot** to see validation, then enter a name,
press Tab and enter an email address. The confirmation stays in memory. The example sends no data.

## Use the controls in your project

Copy the `material/` directory next to your source file and link `aui::views`. The controls draw their
own marks and backgrounds. The three SVG assets belong to the workshop poster only.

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

## Adapt the theme

`material/Theme.h` holds the palette, typography and dimensions. `material::typography` uses points.
At the default text scale, 12 pt gives the 16 dp body size and 10.5 pt gives the 14 dp button label.
`material::layout` uses density-independent pixels. The button's 40 dp face sits inside a 48 dp target.
The checkbox and radio marks measure 18 and 20 dp, with a 40 dp state layer inside a 48 dp target.
The [filled field](https://m3.material.io/components/text-fields/specs) uses 16 dp horizontal
insets and 4 dp top corners. The bottom corners are square. Its underline is 1 dp at rest and
2 dp while focused.

The 56 dp height includes 8 dp above the label, a 16 dp floating label line, a 24 dp input line
and 8 dp below it. An empty, unfocused field centers its label in a 24 dp line. Focus moves the
label from the 28 dp center to the 16 dp center and reduces its type from 12 pt to 9 pt.
The label and editor share the same bounds in a stacked layout, so the input stays in place.
For the corresponding Compose defaults see
[TextFieldDefaults](https://github.com/androidx/androidx/blob/androidx-main/compose/material3/material3/src/commonMain/kotlin/androidx/compose/material3/TextFieldDefaults.kt)
and [text field measurements](https://github.com/androidx/androidx/blob/androidx-main/compose/material3/material3/src/commonMain/kotlin/androidx/compose/material3/internal/TextFieldImpl.kt).

The controls follow the original Material 3 light theme and use AUI's current font. See Google's
[button](https://material-web.dev/components/button/),
[checkbox](https://material-web.dev/components/checkbox/),
[radio](https://material-web.dev/components/radio/) and
[text field](https://material-web.dev/components/text-field/) references and the
[Material Web design tokens](https://github.com/material-components/material-web/tree/main/tokens/versions/v0_192).
This example covers the variants used in this form.

Build `aui.example.material_design` with examples enabled. The UI tests use the filter `MaterialDesignTest.*`.
