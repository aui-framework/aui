# Enabling a button

<!-- aui:example ui -->
Control whether a button accepts input using a checkbox and the Enabled modifier.

![An enabled button and the checkbox that controls it](imgs/enabled.png)

Click the button to open a message box. Clear **Enable preview** and try the same action again.
The button keeps its position and its handler while disabled.

```cpp
.modifier = AUI_REACT(Modifier {} | Enabled { state->buttonEnabled }),
```

Both controls refer to the same property. Only the checkbox changes its value.
Build `aui.example.enabled_dynamic` to run the example.
