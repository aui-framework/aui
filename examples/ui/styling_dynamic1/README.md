# Reactive text color

<!-- aui:example ui -->
Use a checkbox to drive the color of a separate label.

![Checkbox and a label whose color follows the checkbox](imgs/text-color.png)

Select **Green** to change the label from red to green. The checkbox reports the change through
`onCheckedChange`. The label reads the same property inside `AUI_REACT`.

```cpp
Label {
    .modifier = AUI_REACT(Modifier {} | TextColor { state->checked ? AColor::GREEN : AColor::RED }),
    .text = "This text follows the checkbox.",
}
```

The checkbox helper takes `contract::In<bool>`, so callers can supply a constant or a reactive input.
Build `aui.example.styling_dynamic1` to try it.
