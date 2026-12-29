// SPDX-License-Identifier: MPL-2.0
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/TransformOffset.h>
#include <AUI/ASS/Property/TransformRotate.h>
#include <AUI/ASS/Property/TransformScale.h>
#include <AUI/Animator/AnimatedState.h>
#include <AUI/Model/AListModel.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/UITest.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/ADropdownList.h>

using namespace aui;
using namespace ass;
using namespace std::chrono_literals;

namespace {
class UIAnimationTest : public testing::UITest {
protected:
    _<AAnimationClock> clock;

    void SetUp() override {
        UITest::SetUp();
        clock = AAnimationClock::current();
        clock->setPaused(true);
    }

    void TearDown() override {
        clock->setPaused(false);
        UITest::TearDown();
    }
};
}   // namespace

TEST_F(UIAnimationTest, TransformMovesOnlyFollowingPaintWithoutChangingLayout) {
    auto window = _new<AWindow>("Translation", 160_px, 100_px);
    auto view = _new<AView>();
    auto target = _new<AProperty<float>>(0.f);
    auto progress = animateAsState(AUI_REACT(**target), Tween { .duration = 200ms, .easing = animation_curves::Linear {} });
    view->setModifier(
        Modifier {} | FixedSize { 80_px, 40_px } | SolidFill { AColor::BLACK }
        | AUI_REACT(TransformOffset { 40_px * *progress, 0_px })
        | SolidFill { AColor::WHITE });
    window->setContents(Centered {} += {
        view,
    });
    window->show();
    uitest::frame();
    const auto position = view->getPosition();
    auto red = [&](unsigned x) {
        return ScreenshotAnalyzer::makeScreenshot().clip(view).clip({ x, 20 }, { 2, 2 }).averageColor().r;
    };
    EXPECT_GT(red(10), 0.9f);
    *target = 1.f;
    clock->step(100ms);
    uitest::frame();
    EXPECT_LT(red(10), 0.1f);
    EXPECT_GT(red(30), 0.9f);
    clock->step(100ms);
    uitest::frame();
    EXPECT_LT(red(30), 0.1f);
    EXPECT_GT(red(50), 0.9f);
    EXPECT_EQ(view->getSize(), glm::ivec2(80, 40));
    EXPECT_EQ(view->getPosition(), position);
}

TEST_F(UIAnimationTest, RotateAndScaleShareTheCenterAndTheAnimation) {
    auto window = _new<AWindow>("Rotation", 160_px, 100_px);
    auto view = _new<AView>();
    auto target = _new<AProperty<float>>(0.f);
    auto progress = animateAsState(AUI_REACT(**target), Tween { .duration = 100ms });
    auto before = _new<glm::mat4>(1.f);
    auto after = _new<glm::mat4>(1.f);
    Modifier chain = FixedSize { 80_px, 40_px };
    chain.renderBehind([before](Modifier::RenderCtx ctx) { *before = ctx.render.getTransform(); });
    chain = std::move(chain) | AUI_REACT(TransformRotate { 90_deg * *progress })
            | AUI_REACT(TransformScale { 1.f - *progress * 0.5f });
    chain.renderBehind([after](Modifier::RenderCtx ctx) { *after = ctx.render.getTransform(); });
    view->setModifier(std::move(chain));
    window->setContents(Centered {} += {
        view,
    });
    window->show();
    uitest::frame();
    EXPECT_EQ(*before, *after);
    *target = 1.f;
    clock->step(100ms);
    uitest::frame();
    auto relative = glm::inverse(*before) * *after;
    auto center = relative * glm::vec4(40, 20, 0, 1);
    auto right = relative * glm::vec4(60, 20, 0, 1);
    EXPECT_NEAR(center.x, 40.f, 0.01f);
    EXPECT_NEAR(center.y, 20.f, 0.01f);
    EXPECT_NEAR(right.x, 40.f, 0.01f);
    EXPECT_NEAR(right.y, 30.f, 0.01f);
}

namespace {
class PopupWindow final : public AWindow {
    class Popup final : public AOverlappingSurface {
    public:
        void setOverlappingSurfacePosition(glm::ivec2 position) override { setPosition(position); }
        void setOverlappingSurfaceSize(glm::ivec2 size) override { setSize(size); }
    };

public:
    using AWindow::AWindow;

    _<AOverlappingSurface> createOverlappingSurfaceImpl(const glm::ivec2& position, const glm::ivec2& size) override {
        auto popup = _new<Popup>();
        popup->setPosition(position);
        popup->setSize(size);
        return popup;
    }

    void closeOverlappingSurfaceImpl(_<AOverlappingSurface> surface) override {}
};
}   // namespace

TEST_F(UIAnimationTest, DropdownOpensFromTheButtonEdgeAndStopsOnClose) {
    auto window = _new<PopupWindow>("Dropdown", 320_px, 480_px);
    auto dropdown = _new<ADropdownList>(AListModel<AString>::make({ "First", "Second" }));
    window->setContents(Centered {} += {
        dropdown,
    });
    window->show();
    uitest::frame();
    // UITest fits the window to its contents on show. Leave room for either opening direction.
    window->setSize({ 320, 480 });
    int lastBelow = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const bool above = attempt == 2;
        dropdown->setPosition({ 0, lastBelow + int(above) });
        dropdown->onPointerReleased({ { 1, 1 } });
        ASSERT_EQ(window->overlappingSurfaces().size(), 1);
        {
            auto popup = *window->overlappingSurfaces().begin();
            lastBelow = window->getHeight() - dropdown->getHeight() - popup->getHeight();
            ASSERT_GT(lastBelow, popup->getHeight());
            ASSERT_EQ(popup->getViews().size(), 1);
            auto list = popup->getViews().first();
            popup->layout(popup->getPosition(), popup->getSize());
            EXPECT_EQ(list->getHeight(), 0);
            clock->step(75ms);
            popup->layout(popup->getPosition(), popup->getSize());
            EXPECT_GT(list->getHeight(), 0);
            EXPECT_LT(list->getHeight(), popup->getHeight());
            EXPECT_EQ(list->getPosition().y, above ? popup->getHeight() - list->getHeight() : 0);
            if (!above) {
                clock->step(75ms);
                popup->layout(popup->getPosition(), popup->getSize());
                EXPECT_EQ(list->getHeight(), popup->getHeight());
                EXPECT_FALSE(clock->hasAnimations());
            }
        }
        dropdown->destroyWindow();
        EXPECT_TRUE(window->overlappingSurfaces().empty());
        EXPECT_FALSE(clock->hasAnimations());
    }
}
