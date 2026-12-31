# Prism design system

<!-- aui:example ui -->
Build a small UI kit alongside AUI. Prism gives its buttons a gradient, adds a prefix to the text field
and draws its own scrollbars. Labels and layouts come directly from AUI.

![Prism showing the Lunar drift preview, three gradient presets and the Copy CSS action](imgs/design-system.png)

Choose **Sunset** and type a name. The card updates as you type. **Copy CSS** copies the selected gradient
to the clipboard, and **Reset** restores the original name and palette.

## Take one component

Copy `Theme.h` and `Button.h` into your project. The button uses the press feedback from
`examples/ui/material_design/material/`. Copy `Ripple.h` and `Ripple.cpp` next to `Button.h`,
adjust the include to `#include "Ripple.h"` and compile `Ripple.cpp` with your target.
Rename `my_org` to your own namespace. This example needs no image assets.

```cpp
#include "Button.h"

_<AView> applyButton(std::function<void()> apply) {
    using aui::operator+=;
    return my_org::Button { .onClick = std::move(apply) } += {
        my_org::Label {
            .modifier = my_org::typography::text(my_org::typography::BODY, AColor::WHITE),
            .text = "Apply",
        },
    };
}
```

Change `my_org::layout::CONTROL_RADIUS` to adjust the corners of the button, its ripple and the text field.
Font sizes live in `my_org::typography` in points. Layout distances use density-independent pixels.

## Follow the interactions

- **Button.h** shares one `AInteractionSource` between `Clickable`, the gradient and the ripple. Hover lightens
  both gradient stops. A press darkens them and starts a wave under the pointer.
- **TextField.h** places the prefix next to a `BasicTextField`. Clicking the prefix focuses the editor.
  The prefix stays out of the selected text.
- **ScrollArea.h** uses the viewport supplied by AUI. Drag a thumb or turn the mouse wheel to change
  the same scroll position.

To run the editor, build the `aui.example.design_system` target with examples enabled.
