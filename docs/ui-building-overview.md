# UI Building Overview

Start with the AUI design system. A **component** such as `aui::Label` describes what to create.
A **view** such as `ALabel` is the live object that receives events and draws text.

<!-- aui:snippet examples/ui/button1/src/main.cpp AButton_example -->

## Components and children

Write the modifier first, followed by component attributes. Use `+=` on a temporary component to supply
its children. The expression returns a pointer to the live view. AUI calls the same static `render`
function when an empty component appears in a list of children. Use `aui::makeView` to create a view
explicitly, for example to request focus later.

```cpp
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/View/AButton.h>

auto panel = aui::Vertical {
    .modifier = aui::Modifier {} | aui::Background { 0x86cfb7_rgb } | aui::Padding { 16_dp },
} += {
    aui::Label { .text = "Actions" },
    aui::Button { .onClick = [] { ALogger::info("Actions") << "Save"; } } += {
        aui::Label { .text = "Save" },
    },
};
```

Use `aui::setContent(*window, panel)` to fill the host while keeping the root and its modifiers. The older
`window->setContents(panel)` transfers the layout and children to the window.

C++ evaluates the children of `+=` from left to right **before** the parent expression.
Create shared state in a local variable before building the tree. A child cannot rely on a side effect
in the parent initializer. For an inherited color or text style, use a
[view-bound local](ui-custom-views.md#inherit-a-value-through-the-view-tree).
A component can provide the value after its children exist.

## Migrate existing views

Use `aui::Label { .text = "Save" }` for a positional label. Move a button's old `.content` argument
after `+=` and keep its handler in `.onClick`. Replace `AScrollArea::Builder` with `aui::ScrollArea`.
Pass a shared `aui::AScrollAreaState` in `.state` to read scroll metrics or move the viewport later.

A component converts to a live view when assigned to `_<AView>`. This lets a button focus a field
without naming either implementation class. The field reports edits to the same property that supplies its text.

<!-- aui:snippet aui.uitests/tests/UIComponentTest.cpp componentFocus -->

## Extend modifiers

Define `operator|` in the same namespace as your modifier type. Argument-dependent lookup finds
the overload, so application modifiers compose with built-in operations in the same chain.

```cpp
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/View/ALabel.h>

namespace my_org {
struct Badge {};

aui::Modifier operator|(aui::Modifier modifier, Badge) {
    return std::move(modifier) | aui::Background { 0x86cfb7_rgb } | aui::Padding { 8_dp };
}
}

auto badge = aui::Label { .modifier = aui::Modifier {} | my_org::Badge {}, .text = "Ready" };
```

## Animate a paint property

Wrap just the changing part in `AUI_REACT` to keep the chain and the view's layout in place.

```cpp
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/View/AButton.h>

auto color = _new<AProperty<AColor>>(0x6746ed_rgb);
auto button = aui::Button {
    .modifier = aui::Modifier {} | aui::Padding { 12_dp, 24_dp }
        | AUI_REACT(aui::Background { **color, aui::RoundedCornerShape { 14_dp } }),
    .onClick = [color] { *color = 0x167768_rgb; },
} += {
    aui::Label { .text = "Apply" },
};
```

The expression runs during painting. A change to a property it reads requests a redraw.
Keep the expression free of side effects. This form supports `Background`, `SolidFill`, `BackgroundGradient`,
`GradientFill` and `Stroke`. For changes to layout or the composition of the chain, wrap
the complete modifier in `AUI_REACT`. See [Animating views](ui-animations.md) for a continuous transition.

### Removing a modifier

A reactive chain can drop a property. For example, this label returns to its original padding
when the selection clears. The label and its event connections survive both updates.

```cpp
auto selected = _new<AProperty<bool>>(false);
_<ALabel> label = aui::Label {
    .modifier = AUI_REACT(**selected ? aui::Modifier { ass::Padding { 8_dp } } : aui::Modifier {}),
    .text = "Details",
};
```

Padding and margin track each side independently. Size constraints and expansion track each axis.
A reused chain keeps the original values on each view. Compose custom modifiers from built-in properties
to inherit this behavior. Arbitrary side effects in a `then` callback have no automatic undo.

## Build your own UI kit

Keep the standard components while they meet your needs. For a different color, use a modifier.
For new behavior, copy the implementation from the component page or its public header into your project.
Change the namespace and add your own attributes. Here the project keeps AUI's label and vertical layout
and gives its button a gradient, hover feedback and a ripple on press.

Copy [Theme.h](https://github.com/aui-framework/aui/blob/master/examples/ui/design_system/Theme.h)
alongside `Button.h`. The theme separates typography in points from layout in density-independent pixels.
The [Prism example](prism-design-system.md) includes both files and the finished screen.

<!-- aui:snippet examples/ui/design_system/Button.h projectButton -->

AUI recognizes an aggregate with a `contract::In<Modifier>` field called `modifier` and a static
`render` returning a view pointer. Accept `aui::Children content = {}` as a second parameter
for a container. Forward the existing children with `aui::Row {} += std::move(content)`.
To place them between siblings, use `aui::Row {} += { icon, std::move(content), action, }`.
A list contributes its views directly. An empty list adds no layout item or spacing.
Declare `using aui::operator+=;` once in the namespace of your components. C++ then finds the
operator by argument-dependent lookup at each call site.
Capture state by value in callbacks. The aggregate may be gone by the time the callback runs.

The [design system example](https://github.com/aui-framework/aui/tree/master/examples/ui/design_system)
uses the same button for gradient presets and for resetting the editor inside a [custom scroll area](aui_scrollarea.md).
The reset button uses the same neutral color for both gradient stops. Copy
[reset.svg](https://github.com/aui-framework/aui/blob/master/examples/ui/design_system/assets/prism/reset.svg)
to `assets/prism/` and [embed your assets](aui-assets.md) to use the icon.

<!-- aui:snippet examples/ui/design_system/src/main.cpp projectButtonUse -->

For a second implementation, the [Material 3 example](material-design-3.md) builds a filled field,
three button styles and selection controls on the same AUI primitives. In the workshop app,
the price summary accepts an optional leading slot and a trailing block of children. The surface
supplies their text color. The summary sets the default text style for both slots with
`localTextStyle.provide`. Copy the Material kit to `src/material/` and save this example in
`src/workshop/PriceSummary.h`.

<!-- aui:snippet examples/ui/material_design/src/PriceSummary.h PriceSummary_component -->

## Composing modifiers

Read a chain from the outside in. Each padding adds space around everything that follows it.
Use `|` to append an operation or join two chains.

```cpp
auto tile = aui::Modifier {} | aui::Size { 40_dp } | aui::Background { 0x4267e5_rgb };
auto outer = aui::Modifier {} | aui::Padding { 8_dp } | tile; // 56 dp overall
auto inner = tile | aui::Padding { 8_dp };                    // 40 dp overall
```

The first fixed size on each axis constrains later sizes. A background before padding covers the
padding. A background after padding draws inside it. The clickable area follows the same rule.

```cpp
auto action = [] { /* save */ };
auto whole = aui::Modifier {} | aui::Clickable { .onClick = action } | aui::Padding { 12_dp };
auto content = aui::Modifier {} | aui::Padding { 12_dp } | aui::Clickable { .onClick = action };
```

For overlapping click handlers in a chain, the innermost matching handler receives the press.
An outer handler can still receive a press in the strip outside the inner handler.
Use `Padding { vertical, horizontal }` to set the inset on each axis, or
`Padding { top, right, bottom, left }` to set each edge. Use
`Stroke { 1_dp, color, RoundedCornerShape { 12_dp } }` to draw an outline over the contents
at that point in the chain. The outline occupies no layout space.

A clickable container with an action takes focus when pressed. Enable `setFocusNextViewOnTab(true)`
on the window to include it in Tab navigation. Space or Enter activates the focused control on release.

## Arrange a row or column

`Row` places children at the top by default. `Column` aligns them to the start.
Set the arrangement along the main axis and alignment across it.

```cpp
using namespace aui;
auto row = Row {
    .modifier = Modifier {} | FillMaxWidth {},
    .horizontalArrangement = Arrangement::spacedBy(12_dp),
    .verticalAlignment = Alignment::CenterVertically,
} += {
    Label { .text = "Total" },
    Spacer { .modifier = Modifier {} | Weight { 1.f } },
    Label { .text = "$32" },
};
```

In a `Column` the corresponding fields are `verticalArrangement` and `horizontalAlignment`.
Use positive weights to divide the remaining space proportionally after fixed children and gaps.
`fillMaxWidth()`, `fillMaxHeight()` and `fillMaxSize()` request expansion from the parent.
The existing `Horizontal` and `Vertical` containers retain their cross-axis stretching behavior.

## Reuse a modifier

A component can take a single property, a chain of properties or an expression that returns a modifier.
Extract a chain into a function when several components share the same appearance. This follows
[Compose's pattern for reusing modifiers](https://developer.android.com/develop/ui/compose/modifiers#extracting-and-reusing-modifiers).

<!-- aui:snippet examples/ui/styling_dynamic2/src/main.cpp compose_modifiers -->

Use `View { .modifier = AUI_REACT(preview(*state->colorTop, *state->colorBottom)) }` to draw the preview.
The same modifier also works on a label or a container. Applying a modifier to a retained view with
`aui::withModifier(view, std::move(p.modifier))` subscribes the view to changes for its lifetime.
Forward `p.modifier` directly when the root is itself a component.

## Views

[Views](views-overview.md) are basic units to build UIs with AUI. There is a wide range of pre-built views for common UI
elements, such as buttons, labels, and text inputs.

![](imgs/Screenshot_20241218_144940.png)

## Layout

[Layout](layout-managers.md) is flexible and customizable way of managing your views in a logical and visually
appealing manner. From simple linear layouts to complex grid-based adaptive arrangements.

![](imgs/Screenshot_20210714_172900.png)

### Position a child inside an overlay

Use `AbsoluteOffset` inside `aui::Absolute` to place a child relative to the top left of the content area.
The layout measures the child and includes its offset in the size it requests. An expanding child takes
the space left after its offset. Children without an offset keep the existing manual or pivot positioning.

```cpp
using namespace ass;
using aui::operator+=;
auto overlay = aui::Absolute {} += {
    aui::Label {
        .modifier = aui::Modifier {} | AbsoluteOffset { .x = 16_dp, .y = 8_dp },
        .text = "Email",
    },
};
```

Change the offset in a reactive modifier to move the actual view and its hit area. Use `TransformOffset`
for a paint-only translation. The Material Design example uses custom placement for its floating label.

### Measure siblings and place them together

Use `aui::Layout` when positions depend on the measured sizes of other children. For example, an unread badge
can straddle the top right corner of an icon. Reserve room for half the badge, then slide it without measuring
the icon again.

```cpp
#include <AUI/Util/Declarative/Layout.h>
#include <AUI/View/ALabel.h>

_<AView> withBadge(_<AView> icon, _<AProperty<int>> offset) {
    using namespace aui;
    return Layout {
        .measure = [offset](const MeasureScope& scope) {
            const auto [image, badge] = scope.measure<2>();
            const auto x = image.width() - badge.width() / 2;
            const auto y = badge.height() / 2;
            return scope.layout({ x + badge.width(), y + image.height() }, [=](const auto& place) {
                place(image, { 0, y });
                place(badge, { x, **offset });
            });
        },
    } += {
        std::move(icon),
        Label { .text = "12" },
    };
}
```

`measure<2>()` returns two `Placeable` values in child order. Their sizes include margins. Pass them by value
to the placement lambda. The parent applies its padding, so (0, 0) is the top left of the content area.
All coordinates and constraints in the policy use pixels. For a varying number of children, use
`scope.count()` and `scope.measure(index)`. The default constraints pass on the parent's upper bounds
with zero minimums. Use `scope.measure(index, bounds)` to override them.

A child can be measured once and placed once per pass. AUI can probe several constraint sets before
picking the final box. Keep measurement free of side effects. An omitted child is hidden and cannot
receive clicks at its previous position. A `GONE` child retains its index with a zero size.
Never save a `Placeable` for another measurement pass or capture a scope by reference.

| Where a property is read | Work after it changes |
| --- | --- |
| In the measure callback | Invalidate sizing and compute a fresh placement plan |
| Inside the placement lambda | Reuse the measured children and update their positions and hit areas |
| In a reactive paint element such as `AUI_REACT(SolidFill { **ink })` | Redraw the view |

For an animated offset, read the animated value in the placement lambda. Reading it before that lambda
also makes measurement depend on every frame. The Material Design example uses a transition for a
floating label and its hint. Changes to the label's font metrics still require measurement.

## Styles

[ASS](ass.md) supports for custom themes and styling using CSS-like syntax. Customize the look and feel of your UI
using robust styling and theming capabilities.

![](imgs/owrfuihw34iosdfjnfj.jpg)

## Data Binding

[Data binding](property-system.md), based on [signal_slot] "signal-slot", allows to establish a connection between
UI and application data objects.

![](imgs/Screenshot_20250109_065134.png)

## Devtools

[AUI Devtools](devtools.md) provide a set of features that makes it easier to design, test, and debug your UI
components. With visual debugging tools, and more, you can streamline your development workflow and focus on building
amazing user experiences.

![](imgs/Screenshot_20241212_064400.png)

## API Reference

- [All Views](views-overview.md)
- [ASS](ass.md)
    - [Selectors](ass_selectors.md)
    - [Properties](ass_properties.md)
