# AUI Box Model

The AUI Box Model is layout structure for all types of AViews, which combines margin, padding, border, and background
elements to create a visual container, defining the outer appearance of each AView as a rectangular block on-screen.

## Box key components

- **View's content box**: the area are whose size is defined by [AView::measure()] and
  [AView::computeMinMaxAxis()]. The content area is the innermost area, wrapping view's specific contents only (i.e,
  label's text); control it by implementing AView::onIntrinsicMeasure() and
  AView::onComputeIntrinsicMinMaxAxis().
- **View's box**: the area whose size is defined by AView::size(). Use [ass::FixedSize], [ass::MinSize] and
  [ass::MaxSize] to define an acceptable size range. Use [ass::Padding] to add a blank space between view's box
  and view's context box.

  A view is responsible to handle its padding properly. As an AUI user, you wouldn't need to bother about that unless
  you are implementing custom [AView::render()].

  [BackgroundSolid](ass::BackgroundSolid) and similar [ass] properties are fit into this box.

  [Border](ass::Border) property outlines this box from the inner side, and never affects the layout; it's just a
  visual trait.

- **View's margin**: the margin is the outermost layer, wrapping the content, padding, and border as whitespace between
  this box and other elements; control it using [ass::Margin].

  Layout manager of view's parent is responsible to handling margin properly. All
  [layout managers](layout-managers.md) tend to honor children margins; with an exception to [AWindow] (it's
  margin has no effect) and [AAbsoluteLayout] (positioning and sizing is defined manually). As an AUI user, you
  wouldn't need to bother about that unless you are implementing custom layout manager.

In an ordered modifier chain, padding surrounds the following operations. For example,
`Modifier {} | Padding { 8_dp } | Size { 40_dp }` yields a 56 dp box, while
`Modifier {} | Size { 40_dp } | Padding { 8_dp }` leaves 24 dp for content.
See [Composing modifiers](ui-building-overview.md#composing-modifiers).

## Set the label's box

Use padding to separate the text from the border. The margin adds space around the whole label.

```cpp
#include <AUI/ASS/ASS.h>
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/View/ALabel.h>

_<AView> statusBadge() {
    using namespace aui;
    using namespace ass;
    return Label {
        .modifier = Modifier {} | Background { 0xc3ebd7_rgb } | Stroke { 1_dp, 0x426553_rgb }
            | Padding { 8_dp } | Margin { 4_dp },
        .text = "Ready",
    };
}
```

<!-- aui:parse_tests aui.uitests/tests/UIAssSizingModel.cpp -->
