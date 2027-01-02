# Material Design 3

<!-- aui:example ui -->
Build a workshop signup form with a small Material 3 UI kit. The controls and their press feedback live in
`material/`, so you can copy and change them independently of AUI.

![Workshop signup with filled fields, two sessions, a sketch kit option and a live price](imgs/workshop.png)

Choose **Afternoon** to update the time on the poster. Clear **Add a sketch kit** to reduce the price from
$32 to $24. **Clear** empties the form. Click **Reserve spot** to see validation, then enter a name,
press Tab and enter an email address. The confirmation stays in memory. The example sends no data.

## Use the controls in your project

Copy the `material/` directory into `src/` and link `aui::views`. Keep `Ripple.cpp` alongside
`Ripple.h` so `aui_executable` picks up the implementation. If you list sources explicitly, add
`src/material/Ripple.cpp` to your target. Copy
`assets/material/fonts/` into your project's assets at the same path, including `OFL.txt`,
and call `aui_compile_assets(your_target)` in CMake. Copy `assets/material/check.svg` for the
checkbox and the palette preview below. The other three SVGs belong to the workshop poster.

```cpp
#include "material/Button.h"
#include "material/Selection.h"
#include "material/Text.h"
#include "material/TextField.h"

_<AView> options() {
    auto kit = _new<AProperty<bool>>(false);
    auto name = _new<AProperty<AString>>();
    return aui::Column {} += {
        material::TextField {
            .label = material::Text { .text = "Full name" },
            .value = AUI_REACT(**name),
            .onValueChange = [name](AString text) { *name = std::move(text); },
            .placeholder = material::Text { .text = "Jane Doe" },
        },
        material::Checkbox {
            .label = "Include a sketch kit",
            .checked = AUI_REACT(**kit),
            .onCheckedChange = [kit](bool checked) { *kit = checked; },
        },
        material::OutlinedButton {
            .onClick = [name, kit] {
                *kit = false;
                *name = "";
            },
        } += {
            material::Text { .text = "Clear" },
        },
    };
}
```

Set `window->setFocusNextViewOnTab(true)` to move between editors with Tab. Each field wraps a
`BasicTextField`. The label floats above the input while focused or populated. A single property
stores the selected session, so both radio buttons and the poster always show the same choice.

## Switch palettes

Use **Dark theme** and **High contrast** independently. **Use system settings** clears both overrides.
The window and form backgrounds fade over 150 ms unless high contrast is enabled.
Switching palettes keeps the same editors and their text.

The example binds `AApplication::inst().appearance` to the system preferences and the two overrides.
`material/ColorScheme.h` maps this preference to 48 color roles. The baseline palettes use the
[Material 3 color tokens](https://github.com/androidx/androidx/tree/androidx-main/compose/material3/material3/src/commonMain/kotlin/androidx/compose/material3/tokens).
The twelve fixed roles share their tones across light and dark mode. This example increases contrast
by moving foreground colors toward black or white. Zero and negative settings use the baseline palette.

## Override a subtree

`MaterialTheme` supplies a palette to its descendants. Pass a reactive value to recolor the same views
when the palette changes.

```cpp
#include "material/Button.h"
#include "material/Icon.h"
#include "material/Text.h"
#include <AUI/Util/Declarative/Modifiers.h>

auto dark = _new<AProperty<bool>>(true);
auto preview = material::MaterialTheme { .colorScheme = AUI_REACT(**dark ? material::DARK : material::LIGHT) } += {
    material::Button {} += {
        material::Icon { .modifier = aui::Modifier {} | aui::Size { 18_dp }, .url = ":material/check.svg" },
        material::Text { .text = "Preview" },
    },
};
*dark = false;
```

`material::Text` takes its color and text style from the nearest provider. For example, a button supplies the
label style and a color role appropriate to its background. Set `.style` or `.color` on individual text
to override those defaults. `material::Icon` tints white monochrome artwork with the same inherited color.
A color role such as `&ColorScheme::primary` follows the current palette.

Supply `.typography` to change text styles across a subtree. A typography-only theme inherits the outer
palette. A nested palette also keeps the typography above it. Use a role to follow changes to the theme,
or pass a concrete style to keep one label independent.

```cpp
auto preview = material::MaterialTheme {
    .typography = material::Typography {
        .headlineSmall = { 20_pt, 26_pt, 0_pt },
        .bodyLarge = { 14_pt, 20_pt, 0.375_pt },
    },
} += {
    aui::Column {} += {
        material::Text { .text = "Details", .style = &material::Typography::headlineSmall },
        material::Text { .text = "Workshop at the lake" },
    },
};
```

## Compose a custom component

After copying the kit, save this component as `src/workshop/PriceSummary.h`. Give the file a
`#pragma once` header. The caller can supply a leading icon, a row of actions or just a price.
The component forwards its modifier to its outer surface. It chooses the surface color by role so
the nearest theme supplies the actual color.

<!-- aui:snippet examples/ui/material_design/src/PriceSummary.h PriceSummary_component -->

Both `.leading` and the trailing `+=` block accept any number of views. Leave either one out to
omit those children entirely. Moving the lists into the row preserves their order, layout weights
and event handlers. Declaring `using aui::operator+=;` in `namespace workshop` lets C++ find the
operator for `workshop::PriceSummary` without any imports in the caller.

```cpp
#include "workshop/PriceSummary.h"
#include "material/Icon.h"
#include "material/Button.h"

_<AView> checkout(_<AProperty<bool>> dark, std::function<void()> edit) {
    return material::MaterialTheme {
        .colorScheme = AUI_REACT(**dark ? material::DARK : material::LIGHT),
    } += {
        workshop::PriceSummary {
            .modifier = aui::FillMaxWidth {},
            .caption = "Workshop",
            .leading = {
                material::Icon { .modifier = aui::Padding { 0_dp, 8_dp }, .url = ":material/check.svg" },
            },
        } += {
            material::Text { .text = "$32" },
            material::TextButton { .onClick = std::move(edit) } += {
                material::Text { .text = "Edit" },
            },
        },
    };
}
```

Change `*dark` to recolor the existing views. The icon, caption and price inherit
`onPrimaryContainer` from the surface. The summary provides `headlineSmall` to both slots through
`localTextStyle`. Passing a role keeps the price in sync with the nearest theme's typography.
The caption sets its own style and the text button supplies its own foreground and label style
to **Edit**. Moving the component to another theme updates the same descendants.

## Draw with the inherited theme

A custom modifier can read the theme of the view being painted. This stripe uses the palette's
primary color for its outer edge and the surrounding surface's content color for the inner edge.
Include `"material/Theme.h"` and `<AUI/Render/IRenderer.h>`.

<!-- aui:snippet examples/ui/material_design/tests/MaterialDesignTest.cpp themedStripe -->

Append `| workshop_style::Stripe {}` to a modifier. The same chain can paint controls in different
themes. Reading `MaterialTheme::color(ctx)` during drawing tracks the current view and requests a
repaint when its color changes.

For reactive inputs outside drawing, save `const auto colors = material::MaterialTheme::colors(*view);`
once in `render` and use `colors->primary` or `colors.content()` in the expression. The overload
without a view reads the synchronous construction scope. With `+=`, children already exist when
their parent is built, so they need a view binding to follow that parent.

## Adapt the theme

`material/Theme.h` holds the palette provider, typography and dimensions. `material::Typography`
includes all 15 Material 3 text roles. Each style specifies the face, size, line height and letter spacing.
`material::typography::sp` converts Compose sizes at the default font scale into AUI points.
For example, `sp(16)` gives 12 pt for body text and `sp(14)` gives 10.5 pt for button labels.
`material::Text` uses the line height of its
style. `textAppearance` applies the type and color properties to a view with its own height.
`material::layout` uses density-independent pixels. The button's 40 dp face sits inside a 48 dp target.
The checkbox and radio marks both measure 20 dp, with a 40 dp state layer inside a 48 dp target.

## Press feedback

A press anywhere in a selection row starts a centered ripple on the mark. On buttons the wave
starts at the contact point and stops at the rounded edge of the face. The extra touch area
above and below the button stays transparent. `ControlInteraction` in `material/Interaction.h` connects
the parent action to the visible surface. Its state layer fades in over 15 ms on hover and 45 ms
on focus, then fades out over 15 ms. Adjust the hover, focus and press opacities in
`material::opacity` in `material/Theme.h`.

To reuse just the wave, copy `material/Ripple.h` and `material/Ripple.cpp`. The effect needs no assets.
Start with `RippleAnimation::animate()` to see the sequence, then read `RippleState::playWave()`
to see how two waves can overlap.

```cpp
#include "material/Ripple.h"

auto feedback = ass::Modifier {} | material::Ripple {
    .color = AColor(1.f, 1.f, 1.f, 0.16f),
    .radius = 20_dp,
};
```

## Filled text field

The [filled field](https://m3.material.io/components/text-fields/specs) uses 16 dp horizontal
insets and 4 dp top corners. The bottom corners are square. Its underline is 1 dp at rest and
2 dp while focused. The underline changes thickness over 150 ms and shares its animated color
with the label. Hover leaves the field background unchanged.

The default minimum height of 56 dp includes 8 dp above the label, a 16 dp floating label line, a 24 dp input line
and 8 dp below it. An empty, unfocused field centers its label in a 24 dp line. Focus moves the
label from the 28 dp center to the 16 dp center and reduces its type from 12 pt to 9 pt.
One `updateTransition` tracks whether the editor is empty, focused or showing an error. Focus raises
the label over 150 ms. Its size, line height and tracking change together. The optional `placeholder`
waits 67 ms, then fades in over 83 ms. Typing hides it immediately and keeps the label raised after
focus leaves. Without a label, the placeholder appears whenever the field is empty.
A custom `aui::Layout` moves the label independently so the editor keeps its hit area.

On Android, the keyboard's **Next** action moves from name to email. **Done** closes the keyboard.
The caret spans the input line and uses the primary color or the error color. A field with
`.readOnly = true` still allows focus, selection and copying. A field with `.enabled = false` loses
focus and skips keyboard input. Both properties accept reactive expressions.

Clicking a button's caption or padding moves focus to the button. Tab moves through enabled controls.
Press Space or Enter to activate the focused button, radio button or checkbox. Pass a reactive
`.enabled` to disable a control or an `.interactionSource` to observe its presses and focus changes.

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
816 × 508 dp window. The workshop overrides the light surface with `#FFFBFE` to match the reference.
On Linux, CMake picks up HarfBuzz through `pkg-config` when available. It supplies pair adjustments for
fractional text. Other builds use FreeType for kerning. Glyph edges and SVG antialiasing can differ from Skia.
Both implementations give the two text fields a height of 56 dp. At 150%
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

Build `aui.example.material_design` and `Tests` with examples enabled. Run the component tests with
`--gtest_filter=MaterialDesignTest.*`. The form test runs the same steps as the Compose reference and
omits the appearance toolbar. Set `AUI_MATERIAL_SCALE` to the desired percentage to save six screenshots
under `reports/`.

```sh
AUI_MATERIAL_SCALE=150 ./build/bin/Tests '--gtest_filter=WorkshopTest.*'
```

`Signup` runs with the application's default styles. `SignupWithoutStylesheet` temporarily clears the
global rules, checks that the form tree has no stylesheet helpers and repeats the same interactions.
Compare the two sets of six images at the same scale. The test restores the global rules on exit.
