# UI DSL

## Port a screen

In **AUI 7**, the constructor arguments included the children. A style block could appear far below the
container it styled.

```cpp
using namespace declarative;
using namespace ass;

window->setContents(Vertical {
    Label { "Changes saved" },
    Button { "Close" }.connect(&AView::clicked, closeDialog),
} with_style { Padding { 16_dp }, LayoutSpacing { 8_dp } });
```

In **AUI 8**, put the modifier first, followed by named inputs in declaration order. Use `+=` on a temporary
component to supply children. A button can take a label, an icon or a whole layout.

```cpp
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/View/AButton.h>

void showConfirmation(AWindow& window, std::function<void()> closeDialog) {
    using namespace aui;
    using namespace ass;

    setContent(window, Vertical { .modifier = Modifier {} | Padding { 16_dp } | LayoutSpacing { 8_dp } } += {
        Label { .text = "Changes saved" },
        Button { .onClick = std::move(closeDialog) } += {
            Label { .text = "Close" },
        },
    });
}
```

`aui::setContent(window, root)` keeps the root view and makes it expand. The older
`window.setContents(container)` transfers the container's children and layout to the window. It discards the
container itself, including any padding or background on it. Use the latter only when you want that transfer.

### Find the replacement

| In AUI 7 | In AUI 8 |
| --- | --- |
| `using namespace declarative` | `using namespace aui` or qualified names such as `aui::Label` |
| `<AUI/Util/Declarative.h>` | `<AUI/Util/Declarative/Containers.h>` for layouts and the relevant view headers for controls |
| `Label { "Title" }` | `Label { .text = "Title" }` |
| `_new<AButton>("Save")` | `Button {} += { Label { .text = "Save" }, }` |
| `_new<ATextField>()` | `makeView(TextField {})` for the styled editor or `makeView(BasicTextField {})` for the editor alone |
| `AScrollArea::Builder().withContents(child).build()` | `ScrollArea {} += { child, }` |
| `let { ... }` and `slot(receiver)::method` | `AUI_LET { ... }` and `AUI_SLOT(receiver)::method` |
| `with_style { ... }` | `.modifier = ...` on a component. `AUI_OVERRIDE_STYLE { ... }` remains available on existing views. |

A component describes a view. For example, `auto title = aui::Label { .text = "Draft" };` stores the inputs.
Use `auto title = aui::makeView(aui::Label { .text = "Draft" });` when you need to call `title->setText(...)`.
A `+=` expression already returns a view pointer. Prefer `auto` for that result. The public button and group box
now return `_<AViewContainer>`, and both text field components return `_<AAbstractTextField>`.
Review casts, member types and test selectors that mention `AButton`, `AGroupBox`, `ATextField` or `AScrollArea`.

## Keep state outside the component

A value read once during construction stays fixed. Use `AUI_REACT` to subscribe to changes.
Pass the new value back to your model in the event handler. In this example the label and the button both
follow the name as the user types.

```cpp
#include <AUI/ASS/Property/Enabled.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ATextField.h>

_<AView> nameForm(std::function<void(AString)> save) {
    using namespace aui;
    struct State {
        AProperty<AString> name;
    };
    auto state = _new<State>();
    return Vertical {} += {
        TextField {
            .text = AUI_REACT(*state->name),
            .onTextChanged = [state](AString value) { state->name = std::move(value); },
        },
        Label { .text = AUI_REACT(*state->name) },
        Button {
            .modifier = AUI_REACT(Modifier {} | ass::Enabled { !state->name->empty() }),
            .onClick = [state, save = std::move(save)] { save(*state->name); },
        } += {
            Label { .text = "Save" },
        },
    };
}
```

The callbacks capture a shared state object by value. Reading `*state->name` inside `AUI_REACT` registers
a dependency on that property. For a simple two-way binding you can replace the whole `TextField` expression
with `makeView(TextField {}) && state->name`. See [Building a form](../../ui-forms.md).

For a view that should disappear and give up its space, set
`.modifier = AUI_REACT(Modifier {} | (*state->visible ? Visibility::VISIBLE : Visibility::GONE))`.
This keeps the same view alive. Use `aui::Dynamic` when the child itself must be replaced.

## Move the layout out of the loop

Replace `AUI_DECLARATIVE_FOR(item, range, AVerticalLayout)` with `Vertical {} += AUI_FOR(item, range)`.
Use `Horizontal` for `AHorizontalLayout` and `WordWrap` for `AWordWrappingLayout`. The layout and its modifier
apply directly to the list. A scroll area provides the viewport for lazy rows.
Here `**names` dereferences the shared pointer and then reads the property.

```cpp
#include <AUI/View/AForEachUI.h>
#include <AUI/View/AScrollArea.h>

_<AView> namesList(_<AProperty<AVector<AString>>> names, _<aui::AScrollAreaState> scroll) {
    using namespace aui;
    return ScrollArea { .state = std::move(scroll) } += {
        Vertical {} += AUI_FOR(name, **names) {
            return Label { .text = name };
        },
    };
}
```

Create `auto scroll = _new<aui::AScrollAreaState>();` in the caller and keep it for the lifetime of that viewport.
Replace `area->setScrollY(0)` with `scroll->vertical.scrollTo(0)`. Read the current position through
`scroll->vertical.metrics()->position`. A bidirectional range lets AUI release rows that have scrolled away.
For a feed with stable keys, see [Lists and scrolling](../../ui-lists-and-containers.md).

## Check modifier order

AUI 7 stylesheet properties describe one box. In AUI 8, modifier padding surrounds later operations.
This also affects existing AUI 8 chains that still compile. Two consecutive paddings add together.
The first fixed size on an axis constrains subsequent sizes on that axis.

```cpp
// AUI 7
label->setCustomStyle({ ass::Padding { 8_dp }, ass::BackgroundSolid { 0x4267e5_rgb } });

// AUI 8
auto labelWithBackground = aui::Label {
    .modifier = aui::Modifier {} | aui::Background { 0x4267e5_rgb } | aui::Padding { 8_dp },
    .text = "Ready",
};
```

Place the background and click handler before padding to cover the full box. To keep an outer gap
outside the hit area, put that padding first. Include `<AUI/Util/Declarative/Modifiers.h>` for
the built-in operations. Padding takes `{ vertical, horizontal }` for two axes or
`{ top, right, bottom, left }` for four edges. See
[Composing modifiers](../../ui-building-overview.md#composing-modifiers).

Use `Stroke { width, color, shape }` to paint an outline over the children. It rounds positive widths
up to the next whole pixel and uses a one-pixel hairline at zero. At 125% scale, a 1 dp outline
now occupies two pixels.
If you implement `IRenderer`, change the last parameter of `roundedRectangleBorder` from `int` to
`float`. Drawing primitives preserve fractional widths, including the 2.5 px ring of a 2 dp radio button.

If you maintain an AUI 8 preview, replace member calls such as `Modifier {}.size(32_dp).padding(4_dp)`
with `Modifier {} | Size { 32_dp } | Padding { 4_dp }`. Join two chains with `first | second`.
A drawing extension can register callbacks with `renderBackground`, `renderBehind` or `renderAbove`.
The last one runs after the view and its children, in reverse chain order.

Views still accept stylesheets. Code that accessed the protected `AView::mAss` array directly should
use `styleProperty(slot)`. Use `getCustomAss()` for local rules and `invalidateAssHelper()` to rebuild
selector matches. The old helper signal `invalidateFullAss` was removed. Check `getAssHelper()`
before accessing it. Even after `ensureAssUpdated()`, a view with no matching selectors or custom
rules has no helper. A modifier alone does not allocate one. The helper allocates its
image state on first use. Access it through `background().source`, `background().cropping` and
`background().drawable`. The rendering mode is now stored in `imageRendering`.

Scrollbar buttons and handles now get their default size and appearance from the scrollbar.
Selectors targeting the internal `.scrollbar_left`, `.scrollbar_right`, `.scrollbar_up` and
`.scrollbar_down` names no longer match. Use `AScrollbar::setAppearance` to control visibility.
The viewport clips its contents even with an empty global stylesheet.

`ImageFill` defaults to `Sizing::FIT` within the bounds available at its position in the chain.
Put `Padding` before the image to inset it. Put `Padding` after the image to inset only the content.

Clickable containers with an action now take focus when pressed. A text editor loses focus when
you activate a button. A passive interaction source without an action stays outside the Tab order.
Disabling a view also clears its focus. To keep text selectable while preventing edits, use
`editor->setEditable(false)` or `.readOnly = true` in the Material field. Read-only editors no
longer request the on-screen keyboard or report edits for rejected input.
Keep `Horizontal` and `Vertical` if you depend on their default cross-axis stretch.
When switching to `Row` or `Column`, request a full height or width explicitly where needed.

## Port project components

Keep standard components until you need different behavior. Copy the relevant implementation from its public
header into your own namespace, then add the inputs your project needs. For example, use `aui::BasicTextField`
to keep editing and selection while supplying a custom frame and prefix.

AUI recognizes an aggregate with a `modifier` input and a static `render` function. A leaf takes its own
description by value. A container also takes `aui::Children content = {}`. The framework calls `render` when
it needs the view. Move inputs into the new view and capture any state needed later by value.

```cpp
#include <AUI/Util/Declarative/Containers.h>

namespace my_org {
using aui::operator+=;

struct Panel {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> title;

    static _<AViewContainer> render(Panel p, aui::Children content = {}) {
        return aui::Vertical { .modifier = std::move(p.modifier) } += {
            aui::Label { .text = std::move(p.title) },
            std::move(content),
        };
    }
};
}   // namespace my_org

_<AView> statusPanel() {
    return my_org::Panel { .title = "Status" } += {
        aui::Label { .text = "Ready" },
    };
}
```

For early AUI 8 components, change a `render` parameter declared as `AVector<_<AView>>` to
`aui::Children`. This is now a distinct type, so rebuild libraries exposing that signature.
Place `std::move(content)` next to siblings to insert the children directly. Keep a nested
`Column` when you want the entire group to occupy a single slot in the parent layout.

When updating an earlier AUI 8 component, keep a named `contract::In<T>` to access its value through
`operator->`. Reading `value()` or dereferencing a temporary input returns a snapshot by value.
Keep the animation handle too if you subscribe to `AnimatedState::finished()` or `Animatable::changed()`.
Both signals require a live owner.

Declare `using aui::operator+=;` once in the component namespace so callers can use `+=` directly.
For a component backed by an existing view, `aui::withModifier(view, std::move(p.modifier))` binds a constant
or reactive modifier and preserves the concrete pointer type. See [Building a UI kit](../../ui-building-overview.md).

If you copied the [Material 3 example](../../material-design-3.md) from an earlier AUI 8 revision,
rename `material::TextField` inputs `.text`, `.onTextChanged` and `.error` to `.value`, `.onValueChange`
and `.isError`. The built-in `aui::TextField` keeps its existing inputs. You can still pass a string
to `.label` or use a component such as `material::Text { .text = "Email" }`.

## Replace view animators

Replace `setAnimator(...)` and `AAnimator` subclasses with an animated target for each changing value.
Create `animateAsState` once when building the component. Read its current value inside the paint expression
to redraw the fill without rebuilding the layout.

```cpp
#include <AUI/Animator/AnimatedState.h>
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/Util/Declarative/AInteractionSource.h>
#include <AUI/View/AButton.h>

_<AView> action(std::function<void()> run) {
    using namespace aui;
    using namespace std::chrono_literals;
    auto input = _new<AInteractionSource>();
    auto color = animateAsState(AUI_REACT(input->pressed() ? 0x94bbff_rgb : 0xe2edff_rgb),
                                Tween { .duration = 160ms });
    auto surface = buttonSurface();
    surface->setContents(Centered {} += {
        Label { .text = "Run" },
    });
    return withModifier(surface, Modifier {}
        | Clickable { .interactionSource = input, .onClick = std::move(run) }
        | AUI_REACT(Background { *color, RoundedCornerShape { 8_dp } }) | Padding { 12_dp });
}
```

The shared `AInteractionSource` also exposes `hovered()` and `focused()`. Use a separate source for each
independent control. See [Animating views](../../ui-animations.md) for spring motion and deterministic tests.

If you used an earlier development build of AUI 8, update both the property name and the matching header under
`AUI/ASS/Property/`. The `ass` namespace stays the same.

| Earlier name | Current name |
| --- | --- |
| `BackgroundSolidV2` | `SolidFill` |
| `BackgroundGradientV2` | `GradientFill` |
| `BackgroundImageV2` | `ImageFill` |
| `BorderV2` | `Stroke` |
| `BoxShadowInnerV2` | `InnerShadow` |

### Check text measurements

Single-line labels and editors now measure spaces with the font's glyph advance, just as they paint them.
Recheck controls sized from their captions. For a type scale with explicit line heights, use
`VerticalAlign::FONT_CENTER` to center the font's ascent and descent, and `FontRendering::FRACTIONAL`
to keep fractional advances. `ass::LetterSpacing` is declared in `<AUI/ASS/Property/FontSize.h>`.
Existing `VerticalAlign::MIDDLE` keeps its optical centering.

`AFontStyle::size` now stores pixels as a `float`. A 14 dp label at 125% scale can use a 17.5 px
font with `FontRendering::FRACTIONAL`. Other rasterization modes keep integer glyph sizes.
When initializing a style with a metric, use `AFontStyle { .size = (10.5_pt).getValuePx() }`.
For an integer variable, write `.size = float(pixels)` to avoid narrowing in aggregate initialization.

## Windows and custom views

- The three-argument `AWindow(title, width, height)` still works. Replace `WindowStyle`, `ACustomWindow` and
  `ACustomCaptionWindow` with `AWindow::Init`. Set `.modal = true` explicitly on the parent entry for modal
  dialogs. See [Window migration](window-init.md).
- Replace `AWindowBase` with `ASurface` where code needs the rendering surface. `ASurface::current()` returns
  a surface pointer. A surface can be embedded.
- Move `getContentMinimumWidth()` and `getContentMinimumHeight()` overrides into
  `glm::ivec2 onIntrinsicMeasure(AConstraints)`. Implement `onComputeIntrinsicMinMaxAxis(int height)` when the
  layout needs intrinsic width bounds. Keep measurement free of geometry changes. Call `requestLayout()`
  when the preferred size changes.
- Replace `setGeometry(position, size)` with `layout(position, size)`. Place children in
  `onLayout(glm::ivec2 size)`. See [Layout managers](../../layout-managers.md).
