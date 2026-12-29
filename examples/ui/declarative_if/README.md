# Reactive visibility

<!-- aui:example ui -->
Keep a label alive while removing it from the layout when a checkbox is clear.

![Show spoiler checkbox and its revealed label](imgs/visibility.png)

Select **Show spoiler** to reveal the label. Clearing it sets `Visibility::GONE`, which also frees
the space the label occupied.

```cpp
Label {
    .modifier = AUI_REACT(Modifier {} | (state->showSpoiler ? Visibility::VISIBLE : Visibility::GONE)),
    .text = "The butler did it.",
}
```

Use visibility when the same view should keep its state between appearances.
Build `aui.example.declarative_if` to try it.
