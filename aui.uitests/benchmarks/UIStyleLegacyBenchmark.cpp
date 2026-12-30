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
#include <AUI/ASS/Property/Ripple.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/Util/Declarative/Layout.h>
#include "UIBenchmarkScene.h"
#include "AUI/UITest.h"
#include "AUI/Util/AStubWindowManager.h"

namespace {

class StubRenderer : public IRenderer {
public:
    class StubPrerenderedString : public IPrerenderedString {
    public:
        void draw() override {}
        ~StubPrerenderedString() override = default;
        int getWidth() override { return 1; }
        int getHeight() override { return 1; }
    };

    StubRenderer() = default;
    ~StubRenderer() override = default;
    _<IMultiStringCanvas> newMultiStringCanvas(const AFontStyle& style) override {
        class Stub : public IMultiStringCanvas {
        public:
            ~Stub() override = default;
            void addString(const glm::ivec2& position, AStringView text) noexcept override {}
            void addString(const glm::ivec2& position, std::u32string_view text) noexcept override {}
            _<IRenderer::IPrerenderedString> finalize() noexcept override { return _new<StubPrerenderedString>(); }
        };
        return _new<Stub>();
    }
    void rectangle(const ABrush& brush, glm::vec2 position, glm::vec2 size) override {}
    void roundedRectangle(const ABrush& brush, glm::vec2 position, glm::vec2 size, float radius) override {}
    void rectangleBorder(const ABrush& brush, glm::vec2 position, glm::vec2 size, float lineWidth) override {}
    void roundedRectangleBorder(
        const ABrush& brush, glm::vec2 position, glm::vec2 size, float radius, int borderWidth) override {}
    void boxShadow(glm::vec2 position, glm::vec2 size, float blurRadius, const AColor& color) override {}
    void boxShadowInner(
        glm::vec2 position, glm::vec2 size, float blurRadius, float spreadRadius, float borderRadius,
        const AColor& color, glm::vec2 offset) override {}
    void string(glm::vec2 position, const AString& string, const AFontStyle& fs) override {}
    _<IPrerenderedString> prerenderString(glm::vec2 position, const AString& text, const AFontStyle& fs) override {
        return _new<StubPrerenderedString>();
    }
    void lines(const ABrush& brush, AArrayView<glm::vec2> points, const ABorderStyle& style, AMetric width) override {}
    void points(const ABrush& brush, AArrayView<glm::vec2> points, AMetric size) override {}
    void
    lines(const ABrush& brush, AArrayView<std::pair<glm::vec2, glm::vec2>> points, const ABorderStyle& style,
          AMetric width) override {}
    void squareSector(
        const ABrush& brush, const glm::vec2& position, const glm::vec2& size, AAngleRadians begin,
        AAngleRadians end) override {}
    void pushMaskBefore() override {}
    void pushMaskAfter() override {}
    void popMaskBefore() override {}
    void popMaskAfter() override {}
    void setBlending(Blending blending) override {}
    [[nodiscard]] _unique<IRenderViewToTexture> newRenderViewToTexture() noexcept override { return nullptr; }
    void setWindow(ASurface* window) override {}
    glm::mat4 getProjectionMatrix() const override { return glm::mat4(1.0f); }

protected:
    _unique<ITexture> createNewTexture() override {
        class Stub : public ITexture {
        public:
            void setImage(AImageView image) override {}
            ~Stub() override = default;
        };
        return std::make_unique<Stub>();
    }
    void backdrops(glm::ivec2 position, glm::ivec2 size, std::span<ass::Backdrop::Preprocessed> backdrops) override {}
};

}   // namespace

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
enum class PaintStrategy { WHOLE_CHAIN, PAINT_ONLY, IDLE_RIPPLE, ACTIVE_RIPPLE };

void modifierFrame(benchmark::State& state, PaintStrategy strategy) {
    using namespace ass;
    using namespace std::chrono_literals;
    StubRenderer renderer;
    auto color = _new<AProperty<AColor>>(AColor::RED);
    auto clock = _new<AAnimationClock>();
    clock->setPaused(true);
    auto view = _new<AView>();
    view->setSize({ 180, 56 });
    _<aui::RippleState> wave;
    if (strategy == PaintStrategy::WHOLE_CHAIN) {
        aui::withModifier(view, AUI_REACT(
            Modifier {} | Padding { 12_px } | SolidFill { **color } | Margin { 4_px }));
    } else {
        auto style = Modifier {} | Padding { 12_px } | AUI_REACT(SolidFill { **color }) | Margin { 4_px };
        if (strategy == PaintStrategy::IDLE_RIPPLE) {
            style = std::move(style) | Ripple {};
        } else if (strategy == PaintStrategy::ACTIVE_RIPPLE) {
            wave = _new<aui::RippleState>(320ms, clock);
            style = std::move(style) | Ripple { .state = wave };
        }
        view->setModifier(std::move(style));
    }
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

BENCHMARK_CAPTURE(modifierFrame, WholeChain, PaintStrategy::WHOLE_CHAIN);
BENCHMARK_CAPTURE(modifierFrame, PaintOnly, PaintStrategy::PAINT_ONLY);
BENCHMARK_CAPTURE(modifierFrame, IdleRipple, PaintStrategy::IDLE_RIPPLE);
BENCHMARK_CAPTURE(modifierFrame, ActiveRipple, PaintStrategy::ACTIVE_RIPPLE);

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
