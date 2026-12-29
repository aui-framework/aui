# Custom View: Struct or Function

<!-- aui:example ui -->
Build a slider with a plain function or an aggregate with named arguments. Drag either slider
to change the same angle in degrees.

![Two slider implementations bound to an angle of 120 degrees](imgs/sliders.png)

Both versions map a range of 0 to 360 degrees to the slider's normalized range of 0 to 1.
Build `aui.example.ui_struct_or_func` to compare them.

## Two styles

### Function

```cpp
_<AView> sliderMinMax(contract::In<float> value,
                      std::function<void(float)> onValueChanged,
                      contract::In<float> min = 0.f,
                      contract::In<float> max = 100.f);
```

- Positional call site: `sliderMinMax(value, cb, 0.f, 360.f)`.
- The reactive expression captures each input by value, keeping the binding alive after the function returns.

### Struct

```cpp
struct SliderMinMax {
    contract::In<Modifier> modifier;
    contract::In<float> value;
    std::function<void(float)> onValueChanged;
    contract::In<float> min = 0.f;
    contract::In<float> max = 100.f;

    static _<AView> render(SliderMinMax p);
};
```

- Named arguments use designated initializers in declaration order.
- The framework calls `SliderMinMax::render` to create the view. The static method has no `this` pointer.

## Keep callbacks alive

An instance method can accidentally capture a pointer to a temporary component.
The view lives longer than that temporary.

Use a static render method for components and move the inputs used by `AUI_REACT` into local variables.
The expression then owns the inputs it needs after the parameter object is destroyed.

```cpp
_<AView> SliderMinMax::render(SliderMinMax p) {
    auto value = std::move(p.value);
    auto min = std::move(p.min);
    auto max = std::move(p.max);
    return Slider {
        .modifier = std::move(p.modifier),
        .value = AUI_REACT((*value - *min) / (*max - *min)),
        .onValueChanged =
            [onValueChanged = std::move(p.onValueChanged), min, max](float value) {
                onValueChanged(glm::mix(*min, *max, value));
            },
    };
}
```
