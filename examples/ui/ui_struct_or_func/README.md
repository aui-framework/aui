# Custom View: Struct or Function

<!-- aui:example ui -->
Two ways to define a reusable custom view in AUI: a plain **function** and a **aggregate with a static render function** with named
(designated-initializer) parameters.

Both build the same `sliderMinMax` component — a `Slider` remapped from an arbitrary `[min, max]` range onto the
underlying `[0, 1]` slider value. The example wires them to a shared, reactive `State::degrees` property so you can see
that both stay in sync while dragging either slider.

## Two styles

### Function

```cpp
_<AView> sliderMinMax(contract::In<float> value,
                      std::function<void(float)> onValueChanged,
                      contract::In<float> min = 0.f,
                      contract::In<float> max = 100.f);
```

- Positional call site: `sliderMinMax(value, cb, 0.f, 360.f)`.
- Reactivity "just works": the parameters are local variables, so `AUI_REACT([=]...)` copies each `contract::In`
  (bumping its `shared_ptr` refcount) and keeps the reactive chain alive after the function returns.

### Struct

```cpp
struct SliderMinMax {
    ModifierArg modifier;
    contract::In<float> value;
    std::function<void(float)> onValueChanged;
    contract::In<float> min = 0.f;
    contract::In<float> max = 100.f;

    static _<AView> render(SliderMinMax p);
};
```

- Named arguments use designated initializers in declaration order.
- The framework calls `SliderMinMax::render` to create the view. The static method has no `this` pointer.

## The `this`-capture trap (and why it fails to build)

`AUI_REACT(expr)` expands to a `[=]` lambda. `[=]` copies **local variables** by value, but inside a member function it
implicitly captures **`this`** and reaches data members through it. Since a custom-view struct is typically a
temporary, that `this` dangles at the end of the enclosing full-expression while the precomputed reactive property
outlives it — silently breaking reactivity.

On Clang and GCC 16 or newer, `AUI_REACT` promotes the C++20 "implicit `this` capture via `[=]`" deprecation into a hard
**compile error**. So this does **not** build:

```cpp
_<AView> operator()() {
    return Slider {
        .value = AUI_REACT((*value - *min) / (*max - *min)), // ❌ captures `this` → compile error
        ...
    };
}
```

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

## Source Code

<!-- aui:include examples/ui/ui_struct_or_func/src/main.cpp -->
