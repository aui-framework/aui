# Composing modifiers

<!-- aui:example ui -->
Combine a reusable frame with a gradient and update the preview from two RGB controls.

![Gradient builder with independent top and bottom color controls](imgs/gradient.png)

Drag a slider in **Top** or **Bottom**. Each picker updates one color in the shared state.
The preview combines those two colors into a single brush.

```cpp
static Modifier gradient(AColor top, AColor bottom) {
    return BackgroundGradient { top, bottom, 180_deg };
}

static Modifier preview(AColor top, AColor bottom) {
    static const auto frame = Modifier {} | MinSize { 100_dp, 100_dp } | Expanding {};
    return frame | gradient(top, bottom);
}
```

The functions return ordinary modifiers. You can apply the same preview to a view, a label or a container.
The example uses `View { .modifier = AUI_REACT(preview(*state->colorTop, *state->colorBottom)) }`.

For a continuously animated background, keep the frame fixed and wrap just the paint property in
`AUI_REACT`, as in the animated buttons example.

Build `aui.example.styling_dynamic2` to try it.
