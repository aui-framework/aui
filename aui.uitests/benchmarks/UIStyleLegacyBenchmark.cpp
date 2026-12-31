/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <benchmark/benchmark.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/Margin.h>
#include "StubRenderer.h"
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/Util/Declarative/Layout.h>
#include "UIBenchmarkScene.h"
#include "AUI/UITest.h"
#include "AUI/Util/AStubWindowManager.h"

static void UIStyleLegacy(benchmark::State& state) {
    // https://github.com/aui-framework/aui/issues/572
    //
    // This benchmark implements old animation approach based on manually calling setCustomStyle each frame.
    //
    // What does this benchmark tests:
    // - performance of ASS by updating style each frame
    // - side effects caused by updating styles (i.e., whether layout engine triggers recomposition when it does not
    //   de facto needed)
    //
    // What does NOT this benchmark test:
    // - renderer performance
    // - accuracy of animation (i.e., we don't measure frame time to achieve perfect timing)
    //

    uitest::setup();

    AStubWindowManager::setConfig({
      .renderer = std::make_unique<StubRenderer>(),
    });

    auto window = _new<AWindow>();
    _<AView> button = aui::Button {};
    window->setContents(
        aui::Centered {} += {
          button,
        });
    window->pack();
    window->show();

    uitest::frame();

    float time = 0;
    for (auto _2 : state) {
        button->setCustomStyle({ ass::BackgroundSolid {
          glm::mix(glm::vec4(AColor::RED), glm::vec4(AColor::BLUE), glm::sin(time += 0.01f)) } });
        uitest::frame();
    }
}

BENCHMARK(UIStyleLegacy);

namespace {
// Drive the same color changes and draw calls with a stub renderer. Include the property notification,
// layout setters and CPU draw dispatch, excluding the OS event loop, GPU and animation interpolation.
enum class PaintStrategy { WHOLE_CHAIN, PAINT_ONLY };

void modifierFrame(benchmark::State& state, PaintStrategy strategy) {
    using namespace ass;
    StubRenderer renderer;
    auto color = _new<AProperty<AColor>>(AColor::RED);
    auto view = _new<AView>();
    view->setSize({ 180, 56 });
    if (strategy == PaintStrategy::WHOLE_CHAIN) {
        aui::withModifier(view, AUI_REACT(
            Modifier {} | Padding { 12_px } | SolidFill { **color } | Margin { 4_px }));
    } else {
        auto style = Modifier {} | Padding { 12_px } | AUI_REACT(SolidFill { **color }) | Margin { 4_px };
        view->setModifier(std::move(style));
    }
    const ARenderContext context { .render = renderer };
    view->render(context);
    bool red = true;
    for (auto _ : state) {
        red = !red;
        *color = red ? AColor::RED : AColor::BLUE;
        view->render(context);
    }
}
}   // namespace

BENCHMARK_CAPTURE(modifierFrame, WholeChain, PaintStrategy::WHOLE_CHAIN);
BENCHMARK_CAPTURE(modifierFrame, PaintOnly, PaintStrategy::PAINT_ONLY);

namespace {
// Both paths move the same child by one pixel. Only the phase observing the offset differs.
void layoutFrame(benchmark::State& state, bool deferRead) {
    auto offset = _new<AProperty<int>>(0);
    auto child = _new<AView>();
    child->setFixedSize({ 20, 10 });
    std::size_t measurements = 0;
    auto host = aui::Layout {
        .measure = [&](const aui::MeasureScope& scope) {
            ++measurements;
            const auto [box] = scope.measure<1>();
            const auto x = deferRead ? 0 : **offset;
            return scope.layout({ 100, 10 }, [=](const auto& place) {
                place(box, { deferRead ? **offset : x, 0 });
            });
        },
    } += {
        child,
    };
    host->layout({}, { 100, 10 });
    measurements = 0;
    int x = 0;
    for (auto _ : state) {
        x = 1 - x;
        *offset = x;
        host->layout({}, { 100, 10 });
        benchmark::DoNotOptimize(child->getPosition());
    }
    state.counters["measures/frame"] = benchmark::Counter(measurements, benchmark::Counter::kAvgIterations);
    if (child->getPosition().x != x) {
        state.SkipWithError("Placement did not update child position");
    }
}
}   // namespace

BENCHMARK_CAPTURE(layoutFrame, Measure, false);
BENCHMARK_CAPTURE(layoutFrame, Placement, true);

namespace {
// Both paths update the same axis between a fixed prefix and suffix. Include measurement and layout.
void resizeFrame(benchmark::State& state, bool local) {
    using namespace ass;
    auto wide = _new<AProperty<bool>>(false);
    auto view = _new<AView>();
    if (local) {
        view->setModifier(Modifier {} | Padding { 12_px }
                          | AUI_REACT(FixedSize { **wide ? 181_px : 180_px, 56_px }) | Margin { 4_px });
    } else {
        aui::withModifier(view, AUI_REACT(
            Modifier {} | Padding { 12_px } | FixedSize { **wide ? 181_px : 180_px, 56_px } | Margin { 4_px }));
    }
    view->layout({}, view->measure({}));
    bool expanded = false;
    for (auto _ : state) {
        expanded = !expanded;
        *wide = expanded;
        view->layout({}, view->measure({}));
        benchmark::DoNotOptimize(view->getSize());
    }
    if (view->getWidth() != (expanded ? 181 : 180)) {
        state.SkipWithError("The modifier did not change the measured width");
    }
}
}   // namespace

BENCHMARK_CAPTURE(resizeFrame, WholeChain, false);
BENCHMARK_CAPTURE(resizeFrame, SingleProperty, true);
