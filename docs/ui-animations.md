# Animating views

## Animate a target value

In [Animated buttons](animated-buttons.md), press near the edge of **Edit**. The caption reports the exact
position used to start the ripple. Release to switch modes. The color changes over 160 ms while the corners
move toward their new radius. Click **Read** during the transition to see the spring reverse direction.

![Edit pressed at x 48 and y 44 pixels](imgs/examples/animated-buttons/press.png)

## Follow the pointer

1. AUI delivers the pointer position in the receiving view's local pixels. The origin is its upper left corner.
2. `Clickable` publishes a press to the supplied `AInteractionSource`. The event carries the position and pointer ID.
3. `material::Ripple` reads that event to start the wave. The color expression reads `pressed()` and `hovered()` from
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
stops it and disconnects its subscriptions. Reading `value()` or `targetValue()` from a temporary handle
returns a snapshot. Subscribe to `finished()` on a named handle so the animation stays alive.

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

### Draw an animated value

Read the value where you draw it. For example, animate a rectangle's corner radius when the user clicks it.

```cpp
#include <AUI/Animator/Animatable.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/Render/ABrush.h>
#include <AUI/Render/IRenderer.h>

auto radius = _new<aui::Animatable<float>>(0.f);
ass::Modifier shape = ass::Clickable {
    .onClick = [radius] { radius->start(radius->targetValue() == 0.f ? 16.f : 0.f); },
};
shape.renderBehind([radius](ass::Modifier::RenderCtx ctx) {
    ctx.render.roundedRectangle(ASolidBrush { AColor::WHITE }, {}, ctx.size, **radius);
});
```

Attach `shape` to a view. AUI tracks properties read by `renderBehind`, `background` and `Indication::draw`.
Changes request a repaint without reapplying layout. If a branch stops reading a value, the next frame
drops its subscription. You can draw several animated values in one callback.

### Sequence explicit animations

Use `aui::Animatable<T>` for a value you control directly. Read it in `AUI_REACT` just like an animated
property. Call `start(target, spec)` for a single motion or `animateTo(target, spec)` to get an
`AFuture<bool>`. The future resolves to `true` when the animation finishes. Replacing the destination,
calling `stop()` or `snapTo(value)`, or destroying the object resolves it to `false`.
Stopping keeps the current value. Snapping publishes the supplied value immediately.

For motions that share a timeline, take one timestamp from `clock->now()` and pass it to
`animateToAt(startTime, target, spec)` on each value. When a frame arrives late, a motion that
started in the past immediately samples its current value. This keeps consecutive phases aligned
even when a single clock step crosses their boundary.

```cpp
#include <AUI/Animator/Animatable.h>

AFuture<> pulse(_<aui::Animatable<float>> opacity) {
    using namespace std::chrono_literals;
    if (co_await opacity->animateTo(0.5f, aui::Tween { .duration = 100ms })) {
        co_await opacity->animateTo(1.f, aui::Tween { .duration = 150ms });
    }
}
```

Start the sequence with `auto task = pulse(opacity).start(aui::Resume::IMMEDIATE);` and keep the returned
future alive. This mode resumes the coroutine immediately when
its awaited future completes on the same thread. A clock step can finish one phase and start the next
before returning. If a worker completes the future, the original thread processes the continuation
through its message queue. Dropping the task prevents the next phase. The current motion belongs to
the `Animatable` and runs until completion, interruption or destruction.

Use `AFuture<>::all` to wait for several motions and `then` to attach a continuation. Keep the returned future alive.

```cpp
AFuture<bool> reveal(aui::Animatable<float>& alpha, aui::Animatable<float>& scale) {
    return AFuture<>::all(alpha.animateTo(1.f), scale.animateTo(1.f))
        .then([](const auto& result) { return std::get<0>(result) && std::get<1>(result); });
}
```

See [core-async] for cancellation and thread affinity.

### Synchronize several properties

Use `updateTransition` when one change should start several animations together. Here the same press
changes the fill with a tween and the corner radius with a spring.

```cpp
#include <AUI/Animator/Transition.h>
#include <AUI/Util/Declarative/Modifiers.h>

using namespace std::chrono_literals;
using namespace aui;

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
    | AUI_REACT(Background { *fill, RoundedCornerShape { *radius } });
```

The transition evaluates the target once and samples one start time for both animations. Each call to
`animate` returns an `AnimatedState` handle. The handles keep the transition alive when the component
builder returns. Use an enum as the target when the component has more than two states.

For different entry and exit timings, pass a function as the second argument to `animate`. It receives
the last settled state and the new target and returns the spec for this motion. The Material text field
uses this to delay the placeholder on focus and fade it out immediately on blur.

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

The [Material Design 3 example](material-design-3.md) implements press feedback with
`aui::Indication`. To use the wave on its own, copy `examples/ui/material_design/material/Ripple.h`
and `Ripple.cpp` into your project's `src/material/` directory and link `aui::views`.

Append `material::Ripple {}` to a modifier chain to paint a wave where the user presses the primary mouse button
or touches the surface. The wave moves toward the center as it grows. Set `.radius` to the background corner radius to clip the wave to the same shape.

Set `.interactionSource` on a ripple to observe a separate touch target. The visual surface can
remain passive. Use `material::Ripple::Origin::PARENT_CONTACT` when the parent reports the press in its
own coordinates, or `material::Ripple::Origin::CENTER` for a centered wave such as a radio button.

Each view allocates its own state on first press, even if several views share the same chain. To trigger a wave
from another action or choose its duration, pass an explicit `material::RippleState`.

```cpp
#include "material/Ripple.h"
#include <AUI/View/AButton.h>

using namespace std::chrono_literals;

auto ripple = _new<material::RippleState>(500ms);
auto button = aui::Button { .modifier = material::Ripple { .state = ripple } } += {
    aui::Label { .text = "Preview" },
};
ripple->trigger();   // center
ripple->trigger(glm::vec2 { 16, 8 });   // restart at a local position in pixels
```

A new press starts another wave and lets the previous one finish. A programmatic `trigger()` replaces
the existing waves. Call `ripple->cancel()` to clear all waves immediately.

### How a wave runs

Read `RippleAnimation::animate` from top to bottom. A wave expands for 225 ms, waits for the
pointer to lift, then fades out over 150 ms. Holding the pointer down costs no additional frames.

<!-- aui:snippet examples/ui/material_design/material/Ripple.cpp waveSequence -->

`onPointerReleased()` completes the deferred signal. A quick tap can complete it before the
expansion ends. In that case the wait returns immediately. The wave still expands to its full
radius, and a frame at 300 ms already shows the fade halfway through.

<!-- aui:snippet examples/ui/material_design/material/Ripple.cpp waveMotion -->

`AFuture<>::all` runs the three motions together. Opacity reaches its peak after 75 ms.
The radius and center continue moving for another 150 ms.

### Let waves overlap

Each press starts a coroutine owned by the controller's `AAsyncHolder`. The draw callback reads
a property containing the active waves. Registering removal next to insertion keeps the list up to date
even when the controller cancels a wave before release.

<!-- aui:snippet examples/ui/material_design/material/Ripple.cpp playWave -->

The coroutine owns both arguments. Its cleanup runs when the coroutine exits, including cancellation.
The draw callback also tracks the animated values it reads from each wave.

### Custom press feedback

`Ripple` holds the settings. `RippleIndication` handles events and draws the waves for one view.
The modifier connects them in a single call.

<!-- aui:snippet examples/ui/material_design/material/Ripple.cpp rippleModifier -->

Register your own `aui::Indication` with `modifier.indication<MyEffect>(config)`. AUI constructs
`MyEffect(view, config)` for each view. To preserve an animation across modifier changes, implement
`bool update(const Config& config)`. Return `true` after applying the new settings or `false` to
request a fresh instance. AUI replaces the instance automatically when the effect type changes
or the effect has no `update` method.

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
    .modifier = Modifier {} | AUI_REACT(FixedSize { *width, 40_dp })
        | Padding { 8_dp } | Margin { 4_dp },
    .text = "Details",
};
*expanded = true;
```

This form works with `FixedSize`, `MinSize`, `MaxSize`, `Padding`, `Margin`, `Opacity`, `FontSize` and
`LetterSpacing`. AUI keeps the chain and reevaluates the expression that changed. Outer sizes constrain
inner sizes and padding accumulates. See [Composing modifiers](ui-building-overview.md#composing-modifiers). Keep custom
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
