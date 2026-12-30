# Creating a custom view and custom painting

For a new combination of controls, [build a component](#exposing-state). For a drawing surface like the
circle editor below, derive from [AView]. You provide measurement, painting and input handling.
The base class handles styling, focus, hover and data binding.

## Painting

Override `render(ARenderContext)`. Call the base implementation first so the view's background and border from the
stylesheet are painted below your content, then draw with `ctx.render`, which is an [IRenderer]. Coordinates are in
pixels relative to the top left corner of the view.

<!-- aui:snippet examples/7guis/circle_drawer/src/main.cpp custom_render -->

The circle drawer sets its background, border and overflow in the constructor with `setModifier`.
Call `redraw()` when a property used by `render` changes. The constructor connects both the model and
the hovered circle to the same method.

```cpp
connect(mState->circles.changed, me::redraw);
connect(mHoveredCircle.changed, me::redraw);
```

AUI can cache a view's picture or call `render` repeatedly. Keep state changes in event handlers
so that painting the same state twice produces the same picture. See [Render to texture](render-to-texture.md).

## Sizing

By default, a custom view has a minimal size which can be changed from the stylesheet or the modifier.
Use `MinSize`, `FixedSize` and `MaxSize` to constrain it. The circle drawer uses `Expanding {}` to fill
the available space.

If the preferred size depends on the contents, override `onIntrinsicMeasure`. It receives constraints and returns the
size of the content area in pixels. Keep the geometry unchanged during measurement. When the content changes
size, call `requestLayout()` to have AUI measure it again.

```cpp
glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override {
    return { 100, int(mValues.size()) * 20 };
}
```

The layout system is described in [layout-managers]. If the view contains child views, derive from
`AViewContainerBase` and set a layout instead.

## Reacting to input

Override the [pointer and keyboard functions](ui-input-events.md) you need. The circle drawer finds the circle
under the pointer in `onPointerMove` and adds a new one in `onPointerReleased`. Always call the base implementation,
otherwise `clicked` and hover state stop working.

Set the cursor with `setCursor(ACursor::POINTER)`, and offer a right click menu by overriding `composeContextMenu()`,
see [ui-dialogs-and-menus].

## Exposing state

A project component can combine existing views. Give it a `modifier` input, the values to display and
callbacks for user actions. The framework calls its static `render` function to create the view. This is
separate from `AView::render(ARenderContext)`, which paints the view on screen.

This chip displays a name and a count. The caller owns the count. The chip decides how to present it.

```cpp
#include <AUI/ASS/Property/LayoutSpacing.h>
#include <AUI/View/AButton.h>

namespace my_org {
struct Chip {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> label;
    aui::contract::In<AString> text;
    std::function<void()> onClick;

    static _<AViewContainer> render(Chip p) {
        using aui::operator+=;
        auto [modifier, label, text, onClick] = std::move(p);
        return aui::Button {
            .modifier = std::move(modifier),
            .onClick = std::move(onClick),
        } += {
            aui::Horizontal { .modifier = ass::LayoutSpacing { 4_dp } } += {
                aui::Label { .text = std::move(label) },
                aui::Label { .text = AUI_REACT("({})"_format(*text)) },
            },
        };
    }
};
}   // namespace my_org
```

The structured binding gives each input its own name. An expression such as `AUI_REACT(*text)` captures
only `text` by value. Reading `*p.text` inside the expression would capture the entire `Chip`, including
its callback. Avoid references to `p` in callbacks because the description goes away when `render` returns.

Forward an unchanged input directly, as with `std::move(label)`. Use `AUI_REACT` when you derive a value,
as with the parentheses around the count. Both labels update if the caller supplies a reactive input.

```cpp
_<AView> voteChip() {
    struct State {
        AProperty<int> votes = 0;
    };
    auto state = _new<State>();
    return my_org::Chip {
        .label = "Votes",
        .text = AUI_REACT(AString::number(*state->votes)),
        .onClick = [state] { state->votes += 1; },
    };
}
```

For a component that draws its own content, create your `AView` subclass inside the static `render` function
and return `aui::withModifier(view, std::move(p.modifier))`. The helper applies the initial modifier and
keeps it in sync with the caller. See [Properties](property-system.md) and
[Building a UI kit](ui-building-overview.md).

## Share a value during construction

Use `aui::CompositionLocal<T>` for a value that many descendants need, such as a theme.
Declare one key in a shared header. `current()` returns a copy of the nearest value for that key on the
calling thread. Outside a provider it returns the default. Two keys of the same type are independent.

```cpp
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/Util/Declarative/CompositionLocal.h>
#include <AUI/Util/Declarative/Containers.h>

namespace my_org {
struct Theme {
    AProperty<AColor> accent = 0x5644ee_rgb;
};

inline const aui::CompositionLocal<_<Theme>> localTheme { _new<Theme>() };

struct Heading {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> text;

    static _<ALabel> render(Heading p) {
        auto theme = localTheme.current();
        auto [modifier, text] = std::move(p);
        return aui::makeView(aui::Label {
            .modifier = AUI_REACT(aui::Modifier {} | ass::TextColor { *theme->accent } | *modifier),
            .text = std::move(text),
        });
    }
};

_<AView> report(_<Theme> theme, _<Theme> warningTheme) {
    return localTheme.provide(theme, [&] {
        return aui::Vertical {} += {
            Heading { .text = "Report" },
            localTheme.provide(warningTheme, [] {
                return Heading { .text = "Missing data" };
            }),
            Heading { .text = "Totals" },
        };
    });
}
}   // namespace my_org
```

`provide` runs the callback immediately. When the callback returns a component such as `Heading {}`, AUI
builds its view before restoring the previous value. The warning uses `warningTheme`, then the totals use
the report theme again. An exception also restores the previous value.

The lookup itself is a snapshot. `Heading` reads `current()` once and captures the shared theme in
`AUI_REACT`. Assigning `theme->accent` updates the report and totals after `report` returns.
Calling `current()` inside the reactive expression instead would look up the provider active on each
evaluation, which might be the default.

### Deferred children

The scope follows the synchronous call stack. It ends before a later event, a posted task or a lazy
`AUI_FOR` row runs. Capture the value while building the list, then provide it again when building a row.

```cpp
#include <AUI/View/AForEachUI.h>

namespace my_org {
_<AView> headings(AVector<AString> names) {
    auto theme = localTheme.current();
    return aui::Vertical {} += AUI_FOR(name, names) {
        return localTheme.provide(theme, [&] {
            return Heading { .text = name };
        });
    };
}
}   // namespace my_org
```

## Drawing with OpenGL

A view can draw with raw OpenGL, too. In `render`, restore the GL state AUI relies on after your calls. The
`examples/ui/opengl_simple` example draws a triangle this way, and `examples/app/fractal` renders a fractal with a
shader in a custom view.

## Images

Use `aui::Icon { .url = ":img/logo.svg" }` to display an SVG or raster image from
[embedded assets](aui-assets.md). To draw the image behind a view's content, use `ass::ImageFill`.
