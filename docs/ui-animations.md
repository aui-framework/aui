# Animating views

## Animate a target value

In [Animated buttons](animated-buttons.md), press near the edge of **Edit**. The caption reports the exact
position used to start the ripple. Release to switch modes. The color changes over 160 ms while the corners
move toward their new radius. Click **Read** during the transition to see the spring reverse direction.

![Edit pressed at x 48 and y 44 pixels](imgs/examples/animated-buttons/press.png)

## Follow the pointer

1. AUI delivers the pointer position in the receiving view's local pixels. The origin is its upper left corner.
2. `Clickable` publishes a press to the supplied `AInteractionSource`. The event carries the position and pointer ID.
3. `Ripple` reads that event to start the wave. The color expression reads `pressed()` and `hovered()` from
   the same source. A focus border can use `focused()`.
4. A release or cancellation ends the press. The click handler runs on successful activation. A keyboard click
   does not need a pointer position.

Use a separate source for each independently interactive surface. Sharing a source deliberately shares feedback.
The source stays pressed until the last pointer releases or cancels. See
[Compose interactions](https://developer.android.com/develop/ui/compose/touch-input/user-interactions/handling-interactions)
for the corresponding Android model.

<!-- aui:snippet examples/ui/animated_buttons/src/main.cpp animatedButton -->

## Choose the motion

Create `animateAsState` once when building the component. It starts at the initial target. Read the current value
through `*state` inside `AUI_REACT`. Copying the handle shares the animation. Dropping the last handle
stops it and disconnects its subscriptions.

| Spec | Behavior | Example |
| --- | --- | --- |
| `Tween` | Fixed duration with easing. The default is 300 ms. | `Tween { .duration = 160ms }` |
| `Spring` | Preserves velocity when the target changes. | `Spring { .stiffness = 460.f, .dampingRatio = 0.78f }` |
| `Snap` | Switches immediately or after a delay. | `Snap { .delay = 100ms }` |

A tween restarts from the last displayed value. Colors interpolate in RGBA. A spring supports floating-point
values, signed integers and metrics. Its damping ratio controls overshoot. Below 1 the value can overshoot,
at 1 it settles without oscillating, and above 1 it returns more slowly. The visibility threshold is expressed
in the destination unit. The spring stops once displacement and speed are small enough.

Use `targetValue()` to inspect the requested destination and `isRunning()` to query the clock subscription.
Connect to `finished()` to receive the actual final value. Changing the target interrupts the old motion
without reporting completion for that superseded destination.

### Synchronize several properties

Use `updateTransition` when one change should start several animations together. Here the same press
changes the fill with a tween and the corner radius with a spring.

```cpp
#include <AUI/Animator/Transition.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/SolidFill.h>

using namespace std::chrono_literals;
using namespace ass;

auto input = _new<AInteractionSource>();
auto transition = aui::updateTransition(AUI_REACT(input->pressed()));
auto fill = transition.animate([](bool pressed) {
    return pressed ? 0x2545a8_rgb : 0x4267e5_rgb;
}, aui::Tween { .duration = 160ms });
auto radius = transition.animate([](bool pressed) {
    return pressed ? 6_dp : 16_dp;
}, aui::Spring { .stiffness = 460.f, .dampingRatio = 0.78f });

auto surface = Modifier {}
    | Clickable { .interactionSource = input }
    | AUI_REACT(SolidFill { *fill, AShapeRoundedRectangle { *radius } });
```

The transition evaluates the target once and samples one start time for both animations. Each call to
`animate` returns an `AnimatedState` handle. The handles keep the transition alive when the component
builder returns. Use an enum as the target when the component has more than two states.

Read `targetState()` for the latest request and `currentState()` for the last settled state. On release
during the press animation, both properties start from their displayed values and the spring retains its
velocity. `isRunning()` stays true until the last moving property settles or loses its last handle.
These three queries work inside `AUI_REACT`. Pass a clock as the second argument to `updateTransition`
to advance the entire group in a test.

### Pulse with keyframes

```cpp
#include <AUI/Animator/AnimatedState.h>

using namespace std::chrono_literals;

auto selected = _new<AProperty<bool>>(false);
auto pulse = aui::animateAsState(AUI_REACT(**selected ? 1.f : 0.f), aui::Tween {
    .duration = 180ms,
    .easing = aui::Keyframes { { 0.5f, 0.8f } },
    .iterations = 2,
    .repeatMode = aui::RepeatMode::REVERSE,
});
*selected = true;
```

The first half of the outward motion covers 80% of the distance. The second iteration plays backward,
so the pulse ends at its starting value after 360 ms. The delay applies only before the first iteration.
The keyframe times and progress are fractions, with implicit endpoints at (0, 0) and (1, 1).

## Add press feedback

Append `ass::Ripple {}` to a modifier chain to paint a wave where the user presses the primary mouse button
or touches the surface. The wave expands behind the children and fades out over 320 ms. Set `.radius` to the
same corner radius as the background to clip the wave to rounded corners.

Each view allocates its own state on first press, even if several views share the same chain. To trigger a wave
from another action or choose its duration, pass an explicit `aui::RippleState`.

```cpp
#include <AUI/ASS/Property/Ripple.h>
#include <AUI/View/AButton.h>

using namespace std::chrono_literals;

auto ripple = _new<aui::RippleState>(500ms);
auto button = aui::Button { .modifier = ass::Ripple { .state = ripple } } += {
    aui::Label { .text = "Preview" },
};
ripple->trigger();   // center
ripple->trigger(glm::vec2 { 16, 8 });   // restart at a local position in pixels
```

A new press restarts the wave. Call `ripple->cancel()` to clear it. A ripple only requests a repaint while
running. It shares the animation clock with the color and corner radius transitions.

## Inspect a frame

The UI thread shares one clock across animated properties. Open **Animations** in the profiling settings
or the `aui-remote` application to pause, step and change speed. The CLI has the same controls
([agentic-development]). Pause before triggering a state change to capture a specific point in the transition.
A step always uses animation time, even at quarter speed. These controls apply to `animateAsState` and `Ripple`.
Independent timers continue on their own schedules.

For a deterministic test, give the animation its own clock and advance it explicitly.

```cpp
#include <AUI/Animator/AnimatedState.h>

using namespace std::chrono_literals;

auto clock = _new<AAnimationClock>();
clock->setPaused(true);
auto target = _new<AProperty<float>>(0.f);
auto value = aui::animateAsState(
    AUI_REACT(**target), { .duration = 200ms, .easing = aui::animation_curves::Linear {} }, clock);
*target = 10.f;
clock->step(100ms);
EXPECT_FLOAT_EQ(*value, 5.f);
```

## Replace a view animator

For a slide-in, animate a distance and use it in a paint modifier. Move the target to zero after creating
the state. The same progress can drive rotation and scale, keeping all three effects synchronized.

```cpp
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/TransformOffset.h>
#include <AUI/ASS/Property/TransformRotate.h>
#include <AUI/ASS/Property/TransformScale.h>
#include <AUI/View/ALabel.h>

using namespace std::chrono_literals;
using namespace ass;

auto target = _new<AProperty<float>>(0.f);
auto progress = aui::animateAsState(AUI_REACT(**target), aui::Tween { .duration = 300ms });
auto title = aui::Label {
    .modifier = Modifier {}
        | AUI_REACT(TransformOffset { 100_dp * (*progress - 1.f), 0_dp })
        | AUI_REACT(TransformRotate { 15_deg * (*progress - 1.f) })
        | AUI_REACT(TransformScale { 0.8f + 0.2f * *progress }),
    .text = "Welcome",
};
*target = 1.f;
```

Paint modifiers run from left to right. Place a transform before a fill to move both the fill and the
content. Put it after the fill to keep the background stationary. Rotation and scale pivot around the view
center. These transforms leave layout and hit testing unchanged.

## Resize a view and its hit area

Read the animated width in the middle of the chain. The label keeps its padding and margin as the
width changes. Its parent can lay out siblings using the new size.

```cpp
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Margin.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/View/ALabel.h>

using namespace ass;
using namespace std::chrono_literals;

auto expanded = _new<AProperty<bool>>(false);
auto width = aui::animateAsState(AUI_REACT(**expanded ? 192_dp : 112_dp), aui::Tween { .duration = 150ms });
auto title = aui::Label {
    .modifier = Modifier {} | Padding { 8_dp }
        | AUI_REACT(FixedSize { *width, 40_dp }) | Margin { 4_dp },
    .text = "Details",
};
*expanded = true;
```

This form works with `FixedSize`, `MinSize`, `MaxSize`, `Padding`, `Margin`, `Opacity`, `FontSize` and
`LetterSpacing`. AUI keeps the chain and reevaluates the expression that changed. It reapplies the
setters in declaration order, so a later property can still override an earlier one. Keep custom
`then` callbacks repeatable. When the expression stops setting a side or an axis, each view
regains its own previous value unless another element in the chain sets it.

Use `.modifier = AUI_REACT(...)` around the whole chain when several properties must change together
or the set of modifiers changes. For movement that preserves the measured size, read the offset
during [placement](ui-building-overview.md).

Use a separate state for each independent duration or easing curve. Set `Tween::iterations` for repeated
motion and `Tween::repeatMode` to play alternating iterations in reverse. With `.iterations = Tween::FOREVER`,
a nonzero-duration tween repeats until you drop the last state handle or change the target.

For custom painting, define a
property with `static constexpr bool IS_BACKGROUND = false` and `void draw(ass::Modifier::RenderCtx ctx) const`.
Use it in `Modifier {} | AUI_REACT(MyPaint { *progress })` to subscribe only the paint operation.

## Animating a property

Anything that is a function of a property can be animated by changing that property over time. Drive it with an
[ATimer], and let reactive expressions or signals do the rest. The timer example (7GUIs) updates the current time ten
times a second, and a progress bar follows:

<!-- aui:snippet examples/7guis/timer/src/main.cpp example -->

For indeterminate waiting, [ASpinner] and `ASpinnerV2` rotate by themselves; use [AProgressBar] when you know the
progress.

## Performance

Every frame of an animation is a repaint. Keep animated areas small and do not animate in a view that is expensive to
paint; consider [render-to-texture] to cache a complex subtree.
