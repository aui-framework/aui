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
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/View/AButton.h>

auto panel = aui::Vertical {
    .modifier = aui::Modifier {} | ass::Padding { 16_dp } | ass::BackgroundSolidV2 { 0x86cfb7_rgb },
} += {
    aui::Label { .text = "Actions" },
    aui::Button { .onClick = [] { ALogger::info("Actions") << "Save"; } } += {
        aui::Label { .text = "Save" },
    },
};
```

Use `aui::setContent(*window, panel)` to keep the root and its modifiers. The older
`window->setContents(panel)` transfers the layout and children to the window.

C++ evaluates the children of `+=` from left to right **before** the parent expression.
Create shared state in a local variable before building the tree. A child cannot rely on a side effect
in the parent initializer.

## Migrate existing views

Use `aui::Label { .text = "Save" }` for a positional label. Move a button's old `.content` argument
after `+=` and keep its handler in `.onClick`. Replace `AScrollArea::Builder` with `aui::ScrollArea`.
Pass a shared `aui::AScrollAreaState` in `.state` to read scroll metrics or move the viewport later.

A component converts to a live view when assigned to `_<AView>`. This lets a button focus a field
without naming either implementation class. The field reports edits to the same property that supplies its text.

<!-- aui:snippet aui.uitests/tests/UIComponentTest.cpp componentFocus -->

## Extend modifiers

Define an overload next to your own type. Argument-dependent lookup finds it when you build a chain.

```cpp
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/View/ALabel.h>

namespace my_org {
struct Badge {};

aui::Modifier operator|(aui::Modifier modifier, Badge) {
    return std::move(modifier) | ass::Padding { 8_dp } | ass::BackgroundSolidV2 { 0x86cfb7_rgb };
}
}

auto badge = aui::Label { .modifier = aui::Modifier {} | my_org::Badge {}, .text = "Ready" };
```

## Build your own UI kit

Keep the standard components while they meet your needs. For a different color, use a modifier.
For new behavior, copy the implementation from the component page or its public header into your project.
Change the namespace and add your own attributes. Here the project keeps AUI's label and vertical layout
and gives its button an accent color and a small animation on click.

<!-- aui:snippet examples/ui/design_system/Button.h projectButton -->

AUI recognizes an aggregate with a `ModifierArg` field called `modifier` and a static
`render` returning a view pointer. Accept `aui::Children content = {}` as a second parameter
for a container. Import `aui::operator+=` for components outside namespace `aui`.
Capture state by value in callbacks. The aggregate may be gone by the time the callback runs.

The [design system example](https://github.com/aui-framework/aui/tree/master/examples/ui/design_system)
uses both buttons inside a [custom scroll area](aui_scrollarea.md). Both update the same counter.

<!-- aui:snippet examples/ui/design_system/src/main.cpp projectButtonUse -->

## Views

[Views](views-overview.md) are basic units to build UIs with AUI. There is a wide range of pre-built views for common UI
elements, such as buttons, labels, and text inputs.

![](imgs/Screenshot_20241218_144940.png)

## Layout

[Layout](layout-managers.md) is flexible and customizable way of managing your views in a logical and visually
appealing manner. From simple linear layouts to complex grid-based adaptive arrangements.

![](imgs/Screenshot_20210714_172900.png)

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
