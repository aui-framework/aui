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
Independent timers and view animators continue on their own schedules.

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

## Animators

An animator ([AAnimator]) transforms how a view is painted over a period of time. Create one, set the duration in
seconds and assign it to the view. The view is repainted continuously until the animation finishes.

```cpp
auto animator = _new<ATranslationAnimator>(glm::vec2 { -100, 0 });   // slide in from the left
animator->setDuration(0.3f);
view->setAnimator(animator);
```

The other stock animators are `ARotationAnimator` (between two [AAngleRadians], i.e., `0_deg` and `90_deg`) and
`ASizeAnimator`. `AAnimator::combine({ a, b })` runs several at once; `setRepeating(true)` makes the animation loop
(useful for a busy indicator like [ASpinner]); `setCurve` replaces the easing. Ready-made curves live in
`aui::animation_curves` (`Linear`, `CubicBezier`, `Standard`).

Animators change only the painting: the layout and hit testing of the view are not affected, except for
`ASizeAnimator`, which really changes the size.

A custom animator is a class overriding `doAnimation(view, theta, renderer)` where `theta` goes from 0 to 1.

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
