# AUI examples

## Build a UI kit

| [Prism](ui/design_system/README.md) | [Material Design 3](ui/material_design/README.md) |
| --- | --- |
| [![Prism gradient editor](ui/design_system/imgs/design-system.png)](ui/design_system/README.md) | [![Workshop reservation form](ui/material_design/imgs/workshop.png)](ui/material_design/README.md) |
| Copy a gradient button, a text field and a theme into your own namespace. | Compose a booking form with filled fields, radio buttons, a checkbox and two button variants. |

## See where a press goes

[![A ripple centered at a local pointer position](ui/animated_buttons/imgs/press.png)](ui/animated_buttons/README.md)

[Animated buttons](ui/animated_buttons/README.md) shows how a single press drives the wave and the background.
The caption prints the point where the wave starts. Switch back quickly to interrupt the spring.

## Run a sample

From the repository root, configure the examples once and build the target you want.

```sh
cmake -S . -B build -G Ninja -DAUI_BUILD_EXAMPLES=TRUE
cmake --build build --target aui.example.material_design
./build/bin/aui.example.material_design
```

Replace `material_design` with `design_system` or `animated_buttons` to run the other samples.
Browse the [full catalog](https://aui-framework.github.io/master/examples/) for more examples.
