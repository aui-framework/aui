# Migrating from AUI 7 to AUI 8

This guide compares AUI 7.1.2 with AUI 8. The [component changes in PR #666](https://github.com/aui-framework/aui/pull/666)
affect how you build and style a screen. The release also changes string storage, window creation and measurement.
**Review stored text offsets even if your project compiles.** An offset that used to count UTF-16 code units now
counts UTF-8 bytes.

## Start with the build

1. Select the AUI 8 revision you intend to ship. Use C++20 and, on MSVC, the v143 toolset from Visual Studio 2022
   or newer. See [Getting started](getting-started.md).
2. Configure a fresh build directory. Rebuild the application and libraries that exchange AUI types across a
   binary boundary. The representation of types such as `AString` has changed.
3. Port one window at a time. Existing views and new components can be siblings. Start with the root container,
   then migrate its controls and callbacks.

If your code uses a dependency that AUI previously supplied, check your includes and link targets.
AUI uses GLAD for OpenGL loading and Mbed TLS for `aui.crypt`. Projects that call GLEW or OpenSSL directly
need to account for those dependencies separately.

For Android builds, update the Kotlin platform library and the native binaries together. The keyboard
bridge now passes the bounds of the active editor. Remove any workarounds that apply display density
to `_dp` twice, then check the layout on a high-density device. See [Android text input](android.md#text-input).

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
with `makeView(TextField {}) && state->name`. See [Building a form](ui-forms.md).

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
For a feed with stable keys, see [Lists and scrolling](ui-lists-and-containers.md).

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
struct Panel {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> title;

    static _<AViewContainer> render(Panel p, aui::Children content = {}) {
        using aui::operator+=;
        return aui::Vertical { .modifier = std::move(p.modifier) } += {
            aui::Label { .text = std::move(p.title) },
            aui::makeView(aui::Vertical {}, std::move(content)),
        };
    }
};
}   // namespace my_org

_<AView> statusPanel() {
    using aui::operator+=;
    return my_org::Panel { .title = "Status" } += {
        aui::Label { .text = "Ready" },
    };
}
```

Import `aui::operator+=` at call sites outside the `aui` namespace when the left operand belongs to your project.
For a component backed by an existing view, `aui::withModifier(view, std::move(p.modifier))` binds a constant
or reactive modifier and preserves the concrete pointer type. See [Building a UI kit](ui-building-overview.md).

## Replace view animators

Replace `setAnimator(...)` and `AAnimator` subclasses with an animated target for each changing value.
Create `animateAsState` once when building the component. Read its current value inside the paint expression
to redraw the fill without rebuilding the layout.

```cpp
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/Ripple.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/Util/Declarative/AInteractionSource.h>
#include <AUI/View/AButton.h>

_<AView> action(std::function<void()> run) {
    using namespace aui;
    using namespace ass;
    using namespace std::chrono_literals;
    auto input = _new<AInteractionSource>();
    auto color = animateAsState(AUI_REACT(input->pressed() ? 0x94bbff_rgb : 0xe2edff_rgb),
                                Tween { .duration = 160ms });
    auto surface = buttonSurface();
    surface->setContents(Centered {} += {
        Label { .text = "Run" },
    });
    return withModifier(surface, Modifier {} | Padding { 12_dp }
        | Clickable { .interactionSource = input, .onClick = std::move(run) }
        | AUI_REACT(SolidFill { *color, AShapeRoundedRectangle { 8_dp } })
        | Ripple { .radius = 8_dp });
}
```

The shared `AInteractionSource` also exposes `hovered()` and `focused()`. Use a separate source for each
independent control. See [Animating views](ui-animations.md) for spring motion and deterministic tests.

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

## Check changes outside the component API

### Strings and character input

AUI 7 stored `AString` as UTF-16. In AUI 8, `length()`, `find()`, `substr()`, `insert()` and `erase()`
use byte offsets. Use `utf8()` for Unicode code points. A displayed character can span multiple code points.
Convert explicitly with `toUtf16()` at a UTF-16 API boundary.

```cpp
#include <AUI/Common/AString.h>

AString firstCodePoint(const AString& text) {
    if (text.empty()) {
        return {};
    }
    return AString(text.utf8().substr(0, 1).bytes());
}
```

For `AString text = "é!";`, `text.length()` is 3 and `text.utf8().length()` is 2. Also audit
`auto part = text.substr(...);`. It now stores a non-owning `AStringView`. Use `AString part = text.substr(...);`
if the result must survive a change to the original string or its destruction. Update character event overrides
from `onCharEntered(char16_t)` to `onCharEntered(AChar)`. See [Working with text](core-strings.md).

### Windows and custom views

- The three-argument `AWindow(title, width, height)` still works. Replace `WindowStyle`, `ACustomWindow` and
  `ACustomCaptionWindow` with `AWindow::Init`. Set `.modal = true` explicitly on the parent entry for modal
  dialogs. See [Window migration](migration-window-init.md).
- Replace `AWindowBase` with `ASurface` where code needs the rendering surface. `ASurface::current()` returns
  a surface pointer. A surface can be embedded.
- Move `getContentMinimumWidth()` and `getContentMinimumHeight()` overrides into
  `glm::ivec2 onIntrinsicMeasure(AConstraints)`. Implement `onComputeIntrinsicMinMaxAxis(int height)` when the
  layout needs intrinsic width bounds. Keep measurement free of geometry changes. Call `requestLayout()`
  when the preferred size changes.
- Replace `setGeometry(position, size)` with `layout(position, size)`. Place children in
  `onLayout(glm::ivec2 size)`. See [Layout managers](layout-managers.md).

### Ownership and background tasks

- `_<T>`, `_weak<T>` and `_unique<T>` still work. Their longer names are `AArc<T>`, `AWeakArc<T>` and
  `AUnique<T>`. Replace `aui::ptr::manage` with `manage_shared` and `aui::ptr::fake` with `fake_shared`.
  Only the former owns the object. See [Smart pointers](core-smart-pointers.md).
- Replace the old `async { ... }` macro with `AThreadPool::global().async([captures] { ... })`. Keep the
  returned future or store it in an `AAsyncHolder`. Dropping its last owner can cancel the task.
- Replace `ui_thread { ... }` with `AThread::main()->enqueue(receiver, [captures] { ... })` for a receiver
  owned by a shared pointer. The queued work is skipped if the receiver has been destroyed.
  See [Background tasks](core-async.md).

## Verify the port

Check a window with padding on the root, a modal dialog, a list after appending a page and a text field
with accented characters and emoji. Click a button and press Enter to activate a default button, then close the window with
background work outstanding. These checks cover behavior that can change even after the compiler is satisfied.
