// SPDX-License-Identifier: MPL-2.0
#include "../src/Workshop.h"
#include <AUI/Animator/AAnimationClock.h>
#include <AUI/UITest.h>
#include <AUI/ASS/AStylesheet.h>
#include <AUI/Util/Declarative/Modifiers.h>
#include <AUI/View/ATextField.h>
#include <algorithm>
#include <cstdlib>

namespace {
class WorkshopTest : public testing::UITest {
protected:
    void signup(bool checkStyles);
};
using namespace std::chrono_literals;

TEST_F(WorkshopTest, Signup) {
    signup(false);
}

TEST_F(WorkshopTest, SignupWithoutStylesheet) {
    auto& stylesheet = AStylesheet::global();
    auto rules = stylesheet.getRules();
    stylesheet.setRules({});
    AUI_DEFER { stylesheet.setRules(std::move(rules)); };
    signup(true);
}

// Run the same input sequence as the Compose Desktop workshop.
void WorkshopTest::signup(bool checkStyles) {
    const auto previous = *AApplication::inst().appearance;
    AApplication::inst().appearance = [] { return AAppearance {}; };
    AUI_DEFER { AApplication::inst().appearance = [previous] { return previous; }; };
    const auto clock = AAnimationClock::current();
    const auto wasPaused = clock->paused();
    clock->setPaused(true);
    AUI_DEFER { clock->setPaused(wasPaused); };

    const auto percent = std::getenv("AUI_MATERIAL_SCALE");
    const float scale = percent ? AString(percent).toIntOrException() / 100.f : 1.f;
    auto window = _new<AWindow>("Workshop", 816_px * scale, 508_px * scale);
    window->setModifier(aui::Modifier {} | aui::Padding { 0_dp } | aui::Background { material::LIGHT.surfaceContainer });
    aui::setContent(*window, workshop::signup());
    window->show();
    window->setScalingParams({ .scalingFactor = scale });
    uitest::frame();
    auto capture = [&](const AString& scene) {
        window->onPointerMove({ 0, 0 }, {});
        uitest::frame();
        clock->step(400ms);
        if (percent) {
            saveScreenshot(scene);
        } else {
            uitest::frame();
        }
    };

    capture("initial");
    if (checkStyles) {
        auto checkTree = [&](auto& visit, AView& view) -> void {
            EXPECT_FALSE(view.getAssHelper()) << view;
            if (auto container = dynamic_cast<AViewContainerBase*>(&view)) {
                for (const auto& child : container->getViews()) {
                    visit(visit, *child);
                }
            }
        };
        checkTree(checkTree, *window);
    }
    const auto name = By::text("Full name").one();
    const auto email = By::text("Email address").one();
    ASSERT_TRUE(name && email);
    auto fields = By::type<AAbstractTextField>().toVector();
    ASSERT_EQ(fields.size(), 2u);
    std::ranges::sort(fields, {}, [](const auto& field) { return field->getPositionInWindow().y; });
    EXPECT_EQ(fields[0]->getPositionInWindow(), glm::ivec2(444 * scale, 120 * scale));
    EXPECT_EQ(fields[1]->getPositionInWindow(), glm::ivec2(444 * scale, 188 * scale));
    EXPECT_EQ(fields[0]->getSize(), glm::ivec2(300 * scale, 40 * scale));

    By::text("Afternoon").perform(click());
    By::text("Add a sketch kit (+$8)").perform(click());
    capture("selected");
    By::text("$24").check(visible());
    By::text("Saturday, June 12   •   2:00 PM").check(visible());

    By::text("Clear").perform(click());
    capture("cleared");
    By::text("Workshop only").check(visible());
    click()(email);
    capture("focused");
    EXPECT_TRUE(fields[1]->hasFocus());
    By::text("Reserve spot").perform(click());
    capture("validation");
    EXPECT_FALSE(fields[1]->hasFocus());
    By::text("Enter your name").check(visible());

    auto enter = [&](const _<AView>& label, const AString& text) {
        click()(label);
        for (auto c : text) {
            window->onCharEntered(c);
        }
    };
    enter(name, "Anya");
    enter(email, "anya@example.org");
    capture("typed");
    By::text("Reserve spot").perform(click());
    By::text("Spot reserved").check(visible());
    By::text("Edit details").check(visible());
}
}   // namespace
