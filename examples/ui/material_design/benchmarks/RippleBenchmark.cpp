// SPDX-License-Identifier: MPL-2.0
#include "../material/Ripple.h"
#include <benchmark/benchmark.h>
#include <AUI/ASS/Property/Margin.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/View/AView.h>
#include "../../../../aui.uitests/benchmarks/StubRenderer.h"

namespace {
using namespace std::chrono_literals;
using namespace aui;
using material::RippleState;

// Measure the controller alone. modifierFrame/ActiveRipple also includes drawing.
void ripplePress(benchmark::State& state) {
    auto clock = _new<AAnimationClock>();
    clock->setPaused(true);
    RippleState wave(375ms, clock);
    for (auto _ : state) {
        wave.onInteraction({ .type = Interaction::PRESS }, glm::vec2(8, 12));
        state.PauseTiming();
        wave.cancel();
        state.ResumeTiming();
    }
}

void rippleFrame(benchmark::State& state) {
    auto clock = _new<AAnimationClock>();
    clock->setPaused(true);
    RippleState wave(375ms, clock);
    // Sample the first 64 ms, when all three properties are changing.
    while (state.KeepRunningBatch(64)) {
        state.PauseTiming();
        wave.cancel();
        wave.onInteraction({ .type = Interaction::PRESS }, std::nullopt);
        state.ResumeTiming();
        for (int i = 0; i < 64; ++i) {
            clock->step(1ms);
        }
    }
}

void rippleRepeatedTap(benchmark::State& state) {
    auto clock = _new<AAnimationClock>();
    clock->setPaused(true);
    RippleState wave(375ms, clock);
    for (auto _ : state) {
        wave.onInteraction({ .type = Interaction::PRESS }, glm::vec2(8, 12));
        wave.onInteraction({ .type = Interaction::RELEASE }, std::nullopt);
        clock->step(80ms);
    }
}

void rippleDestroy(benchmark::State& state) {
    auto clock = _new<AAnimationClock>();
    clock->setPaused(true);
    for (auto _ : state) {
        state.PauseTiming();
        auto wave = _new<RippleState>(375ms, clock);
        wave->trigger();
        clock->step(16ms);
        state.ResumeTiming();
        wave = nullptr;
    }
}

BENCHMARK(ripplePress);
BENCHMARK(rippleFrame);
BENCHMARK(rippleRepeatedTap);
BENCHMARK(rippleDestroy);

enum class PaintStrategy { IDLE_RIPPLE, ACTIVE_RIPPLE };

void modifierFrame(benchmark::State& state, PaintStrategy strategy) {
    using namespace ass;
    StubRenderer renderer;
    auto color = _new<AProperty<AColor>>(AColor::RED);
    auto clock = _new<AAnimationClock>();
    clock->setPaused(true);
    auto view = _new<AView>();
    view->setSize({ 180, 56 });
    _<RippleState> wave;
    auto style = Modifier {} | Padding { 12_px } | AUI_REACT(SolidFill { **color }) | Margin { 4_px };
    if (strategy == PaintStrategy::ACTIVE_RIPPLE) {
        wave = _new<RippleState>(320ms, clock);
    }
    view->setModifier(std::move(style) | material::Ripple { .state = wave });
    const ARenderContext context { .render = renderer };
    view->render(context);
    bool red = true;
    for (auto _ : state) {
        if (wave) {
            if (!wave->isRunning()) {
                wave->trigger();
            }
            clock->step(16ms);
        }
        red = !red;
        *color = red ? AColor::RED : AColor::BLUE;
        view->render(context);
    }
}
}   // namespace

BENCHMARK_CAPTURE(modifierFrame, IdleRipple, PaintStrategy::IDLE_RIPPLE);
BENCHMARK_CAPTURE(modifierFrame, ActiveRipple, PaintStrategy::ACTIVE_RIPPLE);
