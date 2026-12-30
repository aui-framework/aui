# Lists, scrolling and tabs

This page is about views that hold and organize other content. To create views from a collection of your data
(the usual, reactive way), see [aforeachui]; the classic model-based views are described below.

## Scrolling

Wrap contents with [aui::ScrollArea] to make them scrollable. The area expands by default, so give it room
in the parent layout or limit its size with `MaxSize` or `FixedSize`.

```cpp
#include <AUI/View/ALabel.h>
#include <AUI/View/AScrollArea.h>

using namespace aui;

auto state = _new<AScrollAreaState>();
auto activity = ScrollArea { .stickToEnd = true, .state = state } += {
    Label { .text = "Older activity" },
    Label { .text = "Latest activity" },
};
```

Set `.stickToEnd` for feeds such as chats and logs. A shared `AScrollAreaState` provides scroll metrics
and a `scrollTo(view)` action for bringing a child into view.

[ATextArea] relies on its parent to scroll. Place it in a scroll area, as the notes example does.

## List of views from data

Use `+= AUI_FOR(item, range)` in place of a fixed list of children. Put the modifier on the layout component.
AUI applies it to [AForEachUI] directly. You can switch from `Vertical` to `Horizontal` or `WordWrap`
without changing the loop.

```cpp
using namespace aui;
using namespace ass;

const AVector<AString> tags = { "C++", "UI", "AUI" };
auto chips = WordWrap { .modifier = Padding { 8_dp } } += AUI_FOR(tag, tags) {
    return Label { .modifier = Margin { 2_dp }, .text = tag };
};
```

Place a large vertical or horizontal list inside a `ScrollArea` so AUI can instantiate rows near the viewport.
The example uses stable, unique labels as keys to keep the current row in place when a new page arrives.

<!-- aui:snippet examples/ui/infinite_lazy_list/src/main.cpp lazyList -->

## Model-based list

[AListView] displays a model of strings. A model is a class implementing `IListModel<AString>`, which only needs to tell
the number of items and to return an item by its index. When the data changes, the model emits `dataInserted`,
`dataRemoved` or `dataChanged` so the view updates.

<!-- aui:snippet examples/ui/views/src/DemoListModel.cpp demo_list_model -->

<!-- aui:snippet examples/ui/views/src/ExampleWindow.cpp list_view -->

`AListModel<T>` is a ready-to-use model backed by a vector, and the one that [ADropdownList] takes:
`AListModel<AString>::make({ "one", "two" })`.

The selection is available as `getSelectionModel()` and the `selectionChanged` signal. `setAllowMultipleSelection(true)`
enables multiple selection; `itemDoubleClicked` tells when an item was double clicked.

Prefer [AForEachUI] when items need more than a string. `AListView` suits simple lists, especially with an existing
model.

## Trees

[ATreeView] shows an `ATreeModel<AString>`: an item has a name and optional children. Selection and hovering are
reported with `itemSelected`, `itemMouseClicked`, `itemMouseDoubleClicked` and `itemMouseHover`.

```cpp
_new<ATreeView>(_new<ATreeModel<AString>>(AVector<ATreeModel<AString>::Item>{
    { "dir1", { { "file1" }, { "file2" } } },
    { "dir2", { { "file3" } } },
}))
```

## Tabs

[ATabView] has a row of tab buttons and switches between added views:

```cpp
auto tabs = _new<ATabView>();
tabs->addTab(aui::Centered {} += { aui::Label { .text = "General settings" } }, "General");
tabs->addTab(aui::Centered {} += { aui::Label { .text = "About the app" } }, "About");
```

If tabs should be switched by something else (a sidebar, a wizard's "Next" button), use `APageView` and its
`APageSwitch`.

## Splitters

[ASplitter] lets the user redistribute space between views by dragging the border:

```cpp
ASplitter::Horizontal().withItems({ listView, details }).build()
```

Mark one of the items `Expanding`, so there is a view to take the free space.
See the notes example, which has a list of notes and an editor in a splitter.

## Group boxes and dragging

[aui::GroupBox] draws a titled frame around related controls. [ADragArea] lets the user drag views around inside it:
`ADragArea::convertToDraggable(view, false)` makes a view draggable.
