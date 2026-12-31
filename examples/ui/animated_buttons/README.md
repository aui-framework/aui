# Animated buttons

<!-- aui:example ui -->
Follow a pointer press from a clickable surface to the ripple, the hover color and the selected mode.

![Edit selected with a wave expanding from the press position](imgs/press.png)

Hover over **Edit** and press near its left edge. The wave starts under the pointer. The caption reports
the coordinates in pixels from the button's top left. Release over the button to switch modes. Click **Read**
before the corners finish moving to reverse the spring.

## One source for input

The buttons use `Ripple.h` and `Ripple.cpp` from `examples/ui/material_design/material/`.
Copy both files if you want to reuse the effect.

Each button creates its own `AInteractionSource`. The source exposes the current state and a stream of events.
Use the state to choose a color and the events when the exact contact position matters.

```cpp
auto input = _new<AInteractionSource>();
auto style = aui::Modifier {}
    | ass::Clickable { .interactionSource = input, .onClick = save }
    | AUI_REACT(ass::SolidFill {
        input->pressed() ? 0x392693_rgb :
        input->hovered() ? 0x7756ed_rgb : 0x5c3cdb_rgb,
    })
    | material::Ripple {};
```

The press starts the ripple immediately. The click callback runs only after a successful activation.
For keyboard activation the callback can run without a pointer position.

## Two kinds of motion

The background uses a 160 ms tween. The corners use a spring, which preserves velocity when you change
the target mid-flight. Only the background expression reads both animated values during painting.
The layout and click handler stay in place.

![Read and Edit at rest](imgs/rest.png)

**Read** uses the default wave. **Edit** receives an explicit `material::RippleState` with a 500 ms duration.
Use an external state when you also need to trigger or cancel the wave from code.

Build the `aui.example.animated_buttons` target with examples enabled. The complete implementation
is in `src/main.cpp`.
