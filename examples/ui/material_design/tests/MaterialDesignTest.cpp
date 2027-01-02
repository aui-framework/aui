// SPDX-License-Identifier: MPL-2.0
#include "../src/AppearanceControls.h"
#include "../src/PriceSummary.h"
#include "../material/Button.h"
#include "../material/Icon.h"
#include "../material/Selection.h"
#include "../material/Surface.h"
#include "../material/Text.h"
#include "../material/TextField.h"
#include <AUI/Animator/AAnimationClock.h>
#include <AUI/Platform/AFontManager.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/UITest.h>
#include <AUI/Util/Declarative/Modifiers.h>
#include <array>

namespace {
using MaterialDesignTest = testing::UITest;
using namespace std::chrono_literals;

class PausedClock {
public:
    PausedClock() { mClock->setPaused(true); }
    PausedClock(const PausedClock&) = delete;
    PausedClock& operator=(const PausedClock&) = delete;
    ~PausedClock() { mClock->setPaused(mWasPaused); }

    void advance(AAnimationClock::Time elapsed) const {
        mClock->step(elapsed);
        uitest::frame();
    }

private:
    const _<AAnimationClock> mClock = AAnimationClock::current();
    const bool mWasPaused = mClock->paused();
};

void show(const _<AWindow>& window, aui::Container auto layout, aui::Children children) {
    aui::setContent(*window, aui::makeView(std::move(layout), std::move(children)));
    window->show();
}

auto showControls(const _<AWindow>& window) {
    auto button = aui::makeView(material::Button { .text = "Reserve spot" });
    auto radio = aui::makeView(material::RadioButton { .label = "Morning", .selected = false });
    auto checkbox = aui::makeView(material::Checkbox { .label = "Sketch kit", .checked = false });
    show(window, aui::Vertical {}, { button, radio, checkbox });
    window->setScalingParams({ .scalingFactor = 1.f });
    uitest::frame();
    return std::array { button, radio, checkbox };
}

float sampleRed(glm::ivec2 point) {
    return ScreenshotAnalyzer::makeScreenshot().clip(point, { 2, 2 }).averageColor().r;
}

template <class T>
concept CanReadPrimary = requires(T&& colors) { std::forward<T>(colors)->primary; };

using Palette = decltype(material::MaterialTheme::colors());
static_assert(CanReadPrimary<const Palette&>);
static_assert(!CanReadPrimary<Palette>);

TEST_F(MaterialDesignTest, AppearanceControlsOverrideEachPreferenceIndependently) {
    auto& appearance = AApplication::inst().appearance;
    AUI_DEFER { appearance = [] { return AAppearance {}; }; };
    auto settings = _new<workshop::AppearanceSettings>();
    appearance = AUI_REACT(settings->appearance());
    const auto system = *appearance;
    auto window = _new<AWindow>("Appearance", 760_dp, 100_dp);
    show(window, aui::Vertical {}, { workshop::appearanceControls(settings) });
    uitest::frame();

    By::text("Dark theme").perform(click());
    EXPECT_NE(appearance->colorScheme, system.colorScheme);
    EXPECT_EQ(appearance->contrast, system.contrast);
    By::text("High contrast").perform(click());
    EXPECT_NE(appearance->colorScheme, system.colorScheme);
    EXPECT_NE(appearance->contrast > 0.f, system.contrast > 0.f);
    By::text("Use system settings").perform(click());
    EXPECT_EQ(*appearance, system);
    EXPECT_FALSE(*settings->scheme);
    EXPECT_FALSE(*settings->contrast);
}

TEST_F(MaterialDesignTest, NestedPaletteKeepsItsOwnBindingAfterConstruction) {
    using namespace material;
    auto dark = _new<AProperty<bool>>(true);
    const auto outer = MaterialTheme::colors();
    const auto inner = MaterialTheme::provide(AUI_REACT(**dark ? DARK : LIGHT), [] {
        return localContentColor.provide(&ColorScheme::onPrimaryContainer, [] { return MaterialTheme::colors(); });
    });
    EXPECT_EQ(outer.content(), LIGHT.onSurface);
    EXPECT_EQ(inner.content(), DARK.onPrimaryContainer);
    EXPECT_EQ(inner->primary, DARK.primary);
    EXPECT_EQ(inner->primaryFixed, outer->primaryFixed);
    *dark = false;
    EXPECT_EQ(inner->primary, LIGHT.primary);
    EXPECT_EQ(inner.content(), LIGHT.onPrimaryContainer);
    EXPECT_EQ(outer.content(), LIGHT.onSurface);
}

TEST_F(MaterialDesignTest, PriceSummaryChildrenInheritPaletteAndContentColor) {
    using namespace material;
    auto dark = _new<AProperty<bool>>(true);
    auto total = aui::makeView(Text { .text = "$32" });
    auto currency = aui::makeView(Text { .text = "USD", .style = &Typography::bodySmall });
    auto accent = aui::makeView(Text { .text = "Total", .color = &ColorScheme::primary });
    auto summary = workshop::PriceSummary { .caption = "Workshop" } += {
        total,
        Surface {
            .color = &ColorScheme::secondaryContainer,
            .contentColor = &ColorScheme::onTertiaryContainer,
        } += {
            aui::Column {} += {
                currency,
                accent,
            },
        },
    };
    auto preview = MaterialTheme { .colorScheme = AUI_REACT(**dark ? DARK : LIGHT) } += {
        aui::Column {} += {
            summary,
            Text { .text = "Outside summary" },
        },
    };
    auto window = _new<AWindow>("Summary theme", 360_dp, 180_dp);
    show(window, aui::Column {}, { preview });
    uitest::frame();
    const auto caption = _cast<ALabel>(By::text("Workshop").one());
    const auto outside = _cast<ALabel>(By::text("Outside summary").one());
    ASSERT_TRUE(caption && outside);
    EXPECT_EQ(caption->textColor(), DARK.onPrimaryContainer);
    EXPECT_EQ(total->textColor(), DARK.onPrimaryContainer);
    EXPECT_EQ(currency->textColor(), DARK.onTertiaryContainer);
    EXPECT_EQ(accent->textColor(), DARK.primary);
    EXPECT_EQ(outside->textColor(), DARK.onSurface);
    EXPECT_FLOAT_EQ(caption->getFontStyle().size, typography::BODY_MEDIUM.size.getValuePx());
    EXPECT_FLOAT_EQ(total->getFontStyle().size, typography::HEADLINE_SMALL.size.getValuePx());
    EXPECT_FLOAT_EQ(currency->getFontStyle().size, typography::BODY_SMALL.size.getValuePx());
    EXPECT_FLOAT_EQ(accent->getFontStyle().size, typography::HEADLINE_SMALL.size.getValuePx());
    EXPECT_FLOAT_EQ(outside->getFontStyle().size, typography::BODY_LARGE.size.getValuePx());

    *dark = false;
    uitest::frame();
    EXPECT_EQ(caption->textColor(), LIGHT.onPrimaryContainer);
    EXPECT_EQ(total->textColor(), LIGHT.onPrimaryContainer);
    EXPECT_EQ(currency->textColor(), LIGHT.onTertiaryContainer);
    EXPECT_EQ(accent->textColor(), LIGHT.primary);
    EXPECT_EQ(outside->textColor(), LIGHT.onSurface);
}

/// [themedStripe]
namespace workshop_style {
struct Stripe {};

aui::Modifier operator|(aui::Modifier modifier, Stripe) {
    modifier.renderAbove([](aui::Modifier::RenderCtx ctx) {
        const auto accent = material::MaterialTheme::color(ctx, &material::ColorScheme::primary);
        const auto ink = material::MaterialTheme::color(ctx);
        ctx.render.rectangle(ASolidBrush { accent }, { 0, 0 }, { 4, ctx.size.y });
        ctx.render.rectangle(ASolidBrush { ink }, { 4, 0 }, { 4, ctx.size.y });
    });
    return modifier;
}
}   // namespace workshop_style
/// [themedStripe]

TEST_F(MaterialDesignTest, SharedDrawingModifierReadsEachViewsOwnTheme) {
    using namespace material;
    auto dark = _new<AProperty<bool>>(false);
    auto stripe = aui::Modifier {} | aui::Size { 64_px } | workshop_style::Stripe {};
    auto first = aui::makeView(aui::View { .modifier = stripe });
    auto second = aui::makeView(aui::View { .modifier = stripe });
    auto label = aui::makeView(Text { .text = "Price" });
    auto row = aui::Row {} += { first, label, };
    auto left = Surface { .color = &ColorScheme::primaryContainer } += { row, };
    auto destination = aui::Row {} += { second, };
    auto window = _new<AWindow>("Theme reads", 360_dp, 160_dp);
    show(window, aui::Column {}, {
        MaterialTheme { .colorScheme = AUI_REACT(**dark ? DARK : LIGHT) } += { left, },
        MaterialTheme { .colorScheme = LIGHT } += {
            Surface { .color = &ColorScheme::secondaryContainer } += { destination, },
        },
    });
    auto check = [](const _<AView>& view, AColor accent, AColor ink) {
        auto shot = ScreenshotAnalyzer::makeScreenshot().clip(view);
        EXPECT_EQ(shot.image().get({ 1, 2 }), accent);
        EXPECT_EQ(shot.image().get({ 5, 2 }), ink);
    };
    uitest::frame();
    check(first, LIGHT.primary, LIGHT.onPrimaryContainer);
    check(second, LIGHT.primary, LIGHT.onSecondaryContainer);
    *dark = true;
    uitest::frame();
    check(first, DARK.primary, DARK.onPrimaryContainer);
    EXPECT_EQ(label->textColor(), DARK.onPrimaryContainer);
    check(second, LIGHT.primary, LIGHT.onSecondaryContainer);

    destination->addView(row);
    uitest::frame();
    check(first, LIGHT.primary, LIGHT.onSecondaryContainer);
    EXPECT_EQ(label->textColor(), LIGHT.onSecondaryContainer);
}

TEST_F(MaterialDesignTest, CustomSlotsFollowTheirNewThemeWithoutRebuildingTheContent) {
    using namespace material;
    auto caption = _new<AProperty<AString>>("Tickets");
    auto leading = aui::makeView(Text { .text = "2×" });
    auto action = aui::makeView(Text { .text = "Edit" });
    auto price = aui::makeView(Text { .text = "$24" });
    int clicks = 0;
    auto summary = workshop::PriceSummary {
        .modifier = aui::FillMaxWidth {},
        .caption = AUI_REACT(**caption),
        .leading = { leading, },
    } += {
        price,
        Button { .onClick = [&] { ++clicks; } } += { action, },
    };
    auto light = MaterialTheme { .colorScheme = LIGHT } += { summary, };
    auto dark = aui::makeView(MaterialTheme {
        .colorScheme = DARK,
        .typography = Typography { .headlineSmall = { 17_pt, 24_pt, 0_pt } },
    });
    auto window = _new<AWindow>("Slots", 440_dp, 180_dp);
    show(window, aui::Column {}, { light, dark });
    uitest::frame();
    EXPECT_EQ(leading->textColor(), LIGHT.onPrimaryContainer);
    EXPECT_EQ(price->textColor(), LIGHT.onPrimaryContainer);
    EXPECT_EQ(action->textColor(), LIGHT.onPrimary);
    EXPECT_EQ(price->getParent(), leading->getParent());
    EXPECT_LT(leading->getPositionInWindow().x, price->getPositionInWindow().x);

    dark->addView(summary);
    *caption = "Seats";
    uitest::frame();
    EXPECT_EQ(leading->textColor(), DARK.onPrimaryContainer);
    EXPECT_EQ(price->textColor(), DARK.onPrimaryContainer);
    EXPECT_FLOAT_EQ(leading->getFontStyle().size, (17_pt).getValuePx());
    EXPECT_FLOAT_EQ(price->getFontStyle().size, (17_pt).getValuePx());
    EXPECT_EQ(action->textColor(), DARK.onPrimary);
    EXPECT_FLOAT_EQ(action->getFontStyle().size, typography::LABEL_LARGE.size.getValuePx());
    EXPECT_EQ(By::text("Seats").one()->getParent(), leading->getParent());
    By::value(action).perform(click());
    EXPECT_EQ(clicks, 1);

    dark->disable();
    uitest::frame();
    auto disabledInk = DARK.onSurface;
    disabledInk.a = 0.38f;
    EXPECT_EQ(action->textColor(), disabledInk);
    dark->enable();
    uitest::frame();
    EXPECT_EQ(action->textColor(), DARK.onPrimary);
}

TEST_F(MaterialDesignTest, AppearanceChangesRecolorExistingControlsWithoutReplacingTheEditor) {
    using namespace material;
    auto& appearance = AApplication::inst().appearance;
    AUI_DEFER { appearance = [] { return AAppearance {}; }; };
    auto settings = _new<AProperty<AAppearance>>(AAppearance {});
    appearance = AUI_REACT(**settings);
    auto window = _new<AWindow>("Palette", 320_dp, 180_dp);
    auto field = aui::makeView(TextField { .label = "Name", .value = "Ada" });
    auto button = Button {} += {
        Text { .text = "Apply" },
    };
    show(window, aui::Column {}, { field, button });
    uitest::frame();
    const auto editor = _cast<AAbstractTextField>(field->getViews().back());
    const auto label = _cast<ALabel>(By::text("Apply").one());
    ASSERT_TRUE(editor && label);
    editor->focus();
    editor->setText("Grace");
    EXPECT_EQ(label->textColor(), LIGHT.onPrimary);
    settings->writeScope()->colorScheme = AColorScheme::DARK;
    uitest::frame();
    EXPECT_EQ(label->textColor(), DARK.onPrimary);
    EXPECT_EQ(editor->textColor(), DARK.onSurface);
    EXPECT_TRUE(editor->hasFocus());
    EXPECT_EQ(editor->getText(), "Grace");
    settings->writeScope()->contrast = 1.f;
    uitest::frame();
    EXPECT_EQ(label->textColor(), AColor::BLACK);
    EXPECT_EQ(editor->textColor(), AColor::WHITE);
    EXPECT_EQ(editor->getText(), "Grace");
}

TEST_F(MaterialDesignTest, EmbeddedRobotoFacesCoverCyrillic) {
    using namespace material::typography;
    auto window = _new<AWindow>("Roboto", 320_dp, 180_dp);
    aui::Children controls {
        material::TextField { .label = "Имя", .value = "Алёна" },
        material::Button { .text = "Записаться" },
    };
    show(window, aui::Vertical {}, std::move(controls));
    uitest::frame();

    auto editor = _cast<AAbstractTextField>(By::type<AAbstractTextField>().one());
    auto caption = _cast<ALabel>(By::text("Записаться").one());
    ASSERT_TRUE(editor && caption);
    const auto regular = editor->getFontStyle().font;
    const auto medium = caption->getFontStyle().font;
    ASSERT_TRUE(regular && medium);
    EXPECT_EQ(regular, AFontManager::inst().getFont(AString(REGULAR)));
    EXPECT_EQ(medium, AFontManager::inst().getFont(AString(MEDIUM)));
    EXPECT_NE(regular, medium);
    EXPECT_EQ(regular->getFontFamilyName(), "Roboto");
    EXPECT_EQ(medium->getFontFamilyName(), "Roboto");
    for (auto style : { editor->getFontStyle(), caption->getFontStyle() }) {
        for (char32_t c = U'А'; c <= U'я'; ++c) {
            EXPECT_FALSE(style.getCharacter(c).empty());
        }
        EXPECT_FALSE(style.getCharacter(U'Ё').empty());
        EXPECT_FALSE(style.getCharacter(U'ё').empty());
    }
}

TEST_F(MaterialDesignTest, HoverKeepsTheFilledFieldColor) {
    auto window = _new<AWindow>("Field", 260_dp, 100_dp);
    auto field = aui::makeView(material::TextField { .label = "Name", .value = "Ada" });
    show(window, aui::Vertical {}, { field });
    uitest::frame();
    auto sample = [&] {
        return ScreenshotAnalyzer::makeScreenshot().clip(field).clip({ 6, 12 }, { 2, 2 }).averageColor();
    };
    const auto initial = sample();
    window->onPointerMove(field->getCenterPointInWindow(), {});
    uitest::frame();
    EXPECT_TRUE(field->getViews().back()->isMouseHover());
    EXPECT_EQ(sample(), initial);
}

TEST_F(MaterialDesignTest, ControlsShareHoverAndFocusFeedbackOnTheVisibleSurface) {
    PausedClock clock;
    auto window = _new<AWindow>("Feedback", 300_dp, 240_dp);
    const auto controls = showControls(window);
    const glm::ivec2 outside { 280, 220 };
    window->onPointerMove(outside, {});
    for (const auto& target : controls) {
        const auto surface = target->getViews().front();
        const auto inside = surface->getCenterPointInWindow() + glm::ivec2(0, 14);
        uitest::frame();
        const auto idle = sampleRed(inside);
        window->onPointerMove(inside, {});
        clock.advance(7ms);
        const auto entering = sampleRed(inside);
        clock.advance(8ms);
        const auto hover = sampleRed(inside);
        ASSERT_GT(std::abs(hover - idle), 0.02f);
        EXPECT_NEAR((entering - idle) / (hover - idle), 7.f / 15.f, 0.1f);
        target->onFocusAcquired();
        clock.advance(22ms);
        const auto focusing = sampleRed(inside);
        clock.advance(23ms);
        const auto focus = sampleRed(inside);
        ASSERT_GT(std::abs(focus - idle), std::abs(hover - idle));
        EXPECT_NEAR((focusing - hover) / (focus - hover), 22.f / 45.f, 0.16f);
        window->onPointerMove(outside, {});
        uitest::frame();
        EXPECT_FLOAT_EQ(sampleRed(inside), focus);
        target->onFocusLost();
        clock.advance(15ms);
        EXPECT_FLOAT_EQ(sampleRed(inside), idle);
    }
}

TEST_F(MaterialDesignTest, RipplesStayInsideTheVisibleControlsAfterRelease) {
    PausedClock clock;
    auto window = _new<AWindow>("Waves", 300_dp, 240_dp);
    const auto controls = showControls(window);
    for (const auto& target : controls) {
        const auto surface = target->getViews().front();
        const auto center = surface->getCenterPointInWindow();
        // Press the button face or the label next to a selection mark.
        const auto contact = target->getViews().back()->getCenterPointInWindow();
        const auto inside = center + glm::ivec2(0, 14);
        const auto outside = center + glm::ivec2(0, 21);
        const auto corner = surface->getPositionInWindow() + glm::ivec2(2, 2);
        const auto idle = sampleRed(inside);
        const auto border = sampleRed(outside);
        const auto edge = sampleRed(corner);
        window->onPointerPressed({ contact });
        window->onPointerReleased({ contact });
        clock.advance(144ms);
        EXPECT_GT(std::abs(sampleRed(inside) - idle), 0.02f);
        EXPECT_FLOAT_EQ(sampleRed(outside), border);
        EXPECT_FLOAT_EQ(sampleRed(corner), edge);
        // A focused control keeps its state layer after the ripple ends.
        window->setFocusedView(nullptr);
        clock.advance(231ms);
        EXPECT_FLOAT_EQ(sampleRed(inside), idle);
    }
}

TEST_F(MaterialDesignTest, ButtonsHaveSeparateHandlersAndLargeTouchTargets) {
    auto window = _new<AWindow>("Buttons", 320_dp, 160_dp);
    const auto clicks = _new<int>(0);
    auto add = material::Button { .onClick = [clicks] { ++*clicks; } } += {
        aui::Row { .modifier = ass::LayoutSpacing { 4_dp } } += {
            material::Text { .text = "Add" },
            material::Text { .text = "seat" },
        },
    };
    auto buttons = aui::Row {} += {
        add,
        material::OutlinedButton { .onClick = [clicks] { *clicks = 0; } } += {
            material::Text { .text = "Reset" },
        },
    };
    show(window, aui::Centered {}, { buttons });
    By::text("seat").perform(click());
    By::text("Add").perform(click());
    EXPECT_EQ(*clicks, 2);
    EXPECT_EQ(add->getHeight(), int(material::layout::TOUCH_TARGET));
    EXPECT_EQ(add->getViews().front()->getHeight(), int(material::layout::BUTTON_HEIGHT));
    By::text("Reset").perform(click());
    EXPECT_EQ(*clicks, 0);
}

TEST_F(MaterialDesignTest, ButtonIconAndLabelFollowThePalette) {
    using namespace material;
    const auto icon = [] {
        return aui::makeView(Icon { .modifier = aui::Modifier {} | aui::Size { 20_dp }, .url = ":material/check.svg" });
    };
    const auto filledIcon = icon();
    const auto outlinedIcon = icon();
    const auto filledText = aui::makeView(Text { .text = "Save" });
    const auto outlinedText = aui::makeView(Text { .text = "Apply" });
    const auto filled = Button {} += {
        filledIcon,
        filledText,
    };
    const auto outlined = OutlinedButton {} += {
        outlinedIcon,
        outlinedText,
    };
    auto dark = _new<AProperty<bool>>(false);
    const auto preview = MaterialTheme { .colorScheme = AUI_REACT(**dark ? DARK : LIGHT) } += {
        aui::Row {} += {
            filled,
            outlined,
        },
    };
    auto window = _new<AWindow>("Button content", 320_dp, 100_dp);
    show(window, aui::Centered {}, { preview });
    window->setScalingParams({ .scalingFactor = 1.f });
    uitest::frame();

    const auto medium = AFontManager::inst().getFont(AString(typography::MEDIUM));
    ASSERT_TRUE(medium);
    const auto expectContent = [&](const _<AView>& image, ALabel& label, AColor color) {
        EXPECT_EQ(label.textColor(), color);
        EXPECT_EQ(label.getFontStyle().font, medium);
        EXPECT_FLOAT_EQ(label.getFontStyle().size, typography::LABEL_LARGE.size.getValuePx());
        const auto screenshot = ScreenshotAnalyzer::makeScreenshot().clip(image);
        ASSERT_EQ(screenshot.image().size(), (glm::uvec2 { 20, 20 }));
        // Pixel inside the rising stroke of the 20 by 20 check mark.
        const auto pixel = screenshot.image().get({ 11, 10 });
        EXPECT_LT(glm::distance(glm::vec3(pixel), glm::vec3(color)), 0.05f);
    };
    expectContent(filledIcon, *filledText, LIGHT.onPrimary);
    expectContent(outlinedIcon, *outlinedText, LIGHT.primary);

    *dark = true;
    uitest::frame();
    expectContent(filledIcon, *filledText, DARK.onPrimary);
    expectContent(outlinedIcon, *outlinedText, DARK.primary);
}

TEST_F(MaterialDesignTest, ButtonsMatchComposeDesktopWhenMovingBetweenDisplayScales) {
    auto window = _new<AWindow>("DPI", 800_px, 240_px);
    auto clear = material::OutlinedButton {} += {
        material::Text { .text = "Clear" },
    };
    auto reserve = material::Button {} += {
        material::Text { .text = "Reserve spot" },
    };
    show(window, aui::Row {}, { clear, reserve });
    window->makeCurrent();
    // Bounds from Compose Desktop Material 3 1.8.2 with the same Roboto Medium and 14 sp labels.
    struct Expected {
        float scale;
        int clearWidth;
        int reserveWidth;
    };
    constexpr std::array sizes {
        Expected { 1.f, 82, 131 },
        Expected { 1.25f, 102, 164 },
        Expected { 1.5f, 122, 197 },
        Expected { 1.75f, 143, 229 },
        Expected { 2.f, 163, 262 },
        Expected { 1.f, 82, 131 },
    };
    for (const auto& [scale, clearWidth, reserveWidth] : sizes) {
        SCOPED_TRACE(scale);
        window->setScalingParams({ .scalingFactor = scale });
        uitest::frame();
        EXPECT_EQ(clear->getWidth(), clearWidth);
        EXPECT_EQ(reserve->getWidth(), reserveWidth);
    }
}

TEST_F(MaterialDesignTest, OddSizedMarkCentersOnAnIntegerOrigin) {
    auto window = _new<AWindow>("Selection", 240_px, 180_px);
    auto toggle = aui::makeView(material::Checkbox { .checked = true });
    show(window, aui::Centered {}, { toggle });
    window->setScalingParams({ .scalingFactor = 1.25f });
    uitest::frame();
    const auto shot = ScreenshotAnalyzer::makeScreenshot().clip(toggle);
    ASSERT_EQ(shot.image().size(), glm::uvec2(60));
    for (const auto x : { 18u, 42u }) {
        const auto color = shot.image().get({ x, 30 });
        EXPECT_LT(glm::distance(glm::vec3(color), glm::vec3(material::LIGHT.primary)), 0.02f);
    }
}

TEST_F(MaterialDesignTest, CheckboxFillsBeforeTheCheckFinishes) {
    PausedClock clock;
    auto window = _new<AWindow>("Selection", 240_dp, 160_dp);
    auto checked = _new<AProperty<bool>>(false);
    auto toggle = aui::makeView(material::Checkbox { .label = "Sketch kit", .checked = AUI_REACT(**checked) });
    show(window, aui::Centered {}, { toggle });
    window->setScalingParams({ .scalingFactor = 1.f });
    uitest::frame();
    const auto center = toggle->getViews().front()->getCenterPointInWindow();
    const auto box = center + glm::ivec2(-6, -6);
    const auto tip = center + glm::ivec2(5, -4);
    *checked = true;
    clock.advance(50ms);
    const auto halfBox = sampleRed(box);
    const auto halfTip = sampleRed(tip);
    clock.advance(50ms);
    EXPECT_FLOAT_EQ(sampleRed(box), halfBox);
    EXPECT_GT(sampleRed(tip), halfTip + 0.1f);
}

TEST_F(MaterialDesignTest, CheckboxUsesTheLatestExternalState) {
    auto window = _new<AWindow>("Checkbox", 240_dp, 160_dp);
    auto checked = _new<AProperty<bool>>(false);
    auto toggle = aui::makeView(material::Checkbox {
        .label = "Sketch kit",
        .checked = AUI_REACT(**checked),
        .onCheckedChange = [checked](bool value) { *checked = value; },
    });
    show(window, aui::Centered {}, { toggle });
    By::text("Sketch kit").perform(click());
    EXPECT_TRUE(**checked);
    *checked = false;
    By::text("Sketch kit").perform(click());
    EXPECT_TRUE(**checked);
    By::text("Sketch kit").perform(click());
    EXPECT_FALSE(**checked);
}

TEST_F(MaterialDesignTest, RadioGroupHasOneSourceOfTruth) {
    auto window = _new<AWindow>("Radio", 240_dp, 160_dp);
    auto afternoon = _new<AProperty<bool>>(false);
    aui::Children choices {
        material::RadioButton {
            .label = "Morning",
            .selected = AUI_REACT(!**afternoon),
            .onClick = [afternoon] { *afternoon = false; },
        },
        material::RadioButton {
            .label = "Afternoon",
            .selected = AUI_REACT(**afternoon),
            .onClick = [afternoon] { *afternoon = true; },
        },
    };
    show(window, aui::Vertical {}, std::move(choices));
    By::text("Afternoon").perform(click());
    EXPECT_TRUE(**afternoon);
    By::text("Afternoon").perform(click());
    EXPECT_TRUE(**afternoon);
    By::text("Morning").perform(click());
    EXPECT_FALSE(**afternoon);
}

TEST_F(MaterialDesignTest, TextStylesUseComposeDesktopTracking) {
    using namespace material;
    auto window = _new<AWindow>("Type scale", 380_dp, 170_dp);
    auto session = aui::makeView(Text { .text = "Session", .style = &Typography::titleMedium });
    auto package = aui::makeView(Text { .text = "Workshop + sketch kit", .style = &Typography::bodyMedium });
    auto display = aui::makeView(Text { .text = "Lake", .style = &Typography::displayLarge });
    show(window, aui::Column {}, { session, package, display });
    window->setScalingParams({ .scalingFactor = 1.5f });
    uitest::frame();
    EXPECT_FLOAT_EQ(session->getFontStyle().letterSpacing, 0.3f);
    EXPECT_FLOAT_EQ(package->getFontStyle().letterSpacing, 0.3f);
    EXPECT_FLOAT_EQ(display->getFontStyle().letterSpacing, -0.3f);
    EXPECT_FLOAT_EQ(display->getFontStyle().size, 85.5f);
    EXPECT_EQ(session->getWidth(), 88);
}

TEST_F(MaterialDesignTest, CaretUsesTheInputLineAndTheAnimationClock) {
    PausedClock clock;
    auto window = _new<AWindow>("Caret", 260_dp, 120_dp);
    auto error = _new<AProperty<bool>>(false);
    auto field = aui::makeView(material::TextField { .label = "Name", .value = "", .isError = AUI_REACT(**error) });
    show(window, aui::Centered {}, { field });
    window->setScalingParams({ .scalingFactor = 1.f });
    uitest::frame();
    const auto editor = _cast<AAbstractTextField>(field->getViews().back());
    ASSERT_TRUE(editor);
    window->setFocusedView(editor);
    const auto checkPixel = [&](unsigned y, AColor color) {
        const auto pixel = ScreenshotAnalyzer::makeScreenshot().clip(editor).image().get({ 0, y });
        EXPECT_LT(glm::distance(glm::vec3(pixel), glm::vec3(color)), 0.02f);
    };
    clock.advance(400ms);
    checkPixel(16, material::LIGHT.primary);
    checkPixel(39, material::LIGHT.primary);
    clock.advance(100ms);
    checkPixel(25, material::LIGHT.surfaceContainerHighest);
    *error = true;
    clock.advance(500ms);
    checkPixel(25, material::LIGHT.error);
}

TEST_F(MaterialDesignTest, TextFieldKeepsLabelOutsideEditableText) {
    auto window = _new<AWindow>("Field", 260_dp, 120_dp);
    auto value = _new<AProperty<AString>>();
    auto field = aui::makeView(material::TextField {
        .label = material::Text { .text = "Name" },
        .value = AUI_REACT(**value),
        .onValueChange = [value](AString name) { *value = std::move(name); },
    });
    show(window, aui::Centered {}, { field });
    By::text("Name").perform(click());
    auto editor = _cast<AAbstractTextField>(By::type<AAbstractTextField>().one());
    ASSERT_TRUE(editor);
    EXPECT_TRUE(editor->hasFocus());
    EXPECT_EQ(field->getHeight(), int(material::layout::FIELD_HEIGHT));
    editor->onCharEntered('M');
    EXPECT_EQ(**value, "M");
    *value = "Maya";
    EXPECT_EQ(editor->getText(), "Maya");
}

TEST_F(MaterialDesignTest, TabMovesBetweenEditorsAndFloatsTheActiveLabel) {
    PausedClock clock;
    auto window = _new<AWindow>("Tab", 300_dp, 180_dp);
    window->setFocusNextViewOnTab(true);
    auto first = aui::makeView(material::TextField {
        .label = "Name",
        .value = "",
        .inputAction = ATextInputActionIcon::NEXT,
    });
    auto value = _new<AProperty<AString>>();
    auto second = aui::makeView(material::TextField {
        .label = material::Text { .text = "Email" },
        .value = AUI_REACT(**value),
        .onValueChange = [value](AString text) { *value = std::move(text); },
        .inputType = ATextInputType::EMAIL,
        .inputAction = ATextInputActionIcon::DONE,
        .placeholder = material::Text { .text = "name@example.com" },
    });
    show(window, aui::Vertical {}, { first, second });
    By::text("Name").perform(click());
    auto name = _cast<AAbstractTextField>(first->getViews().back());
    auto email = _cast<AAbstractTextField>(second->getViews().back());
    ASSERT_TRUE(name && email);
    EXPECT_EQ(name->textInputActionIcon(), ATextInputActionIcon::NEXT);
    EXPECT_EQ(email->textInputActionIcon(), ATextInputActionIcon::DONE);
    EXPECT_EQ(email->textInputType(), ATextInputType::EMAIL);
    ASSERT_TRUE(name->hasFocus());

    const auto firstLabel = _cast<ALabel>(By::text("Name").one());
    const auto secondLabel = _cast<ALabel>(By::text("Email").one());
    ASSERT_TRUE(firstLabel && secondLabel);
    ASSERT_EQ(second->getViews().size(), 3u);
    auto hint = second->getViews()[1];
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);

    const auto labelY = [](const AView& label, const AView& field) {
        return label.getPositionInWindow().y - field.getPositionInWindow().y;
    };
    const int startY = labelY(*firstLabel, *first);
    EXPECT_EQ(startY, int(16_dp));
    const auto editorBounds = name->getPosition();
    clock.advance(60ms);
    EXPECT_LT(labelY(*firstLabel, *first), startY);
    EXPECT_GT(labelY(*firstLabel, *first), int(8_dp));
    EXPECT_LT(firstLabel->getFontStyle().size, int(16_dp));
    EXPECT_GT(firstLabel->getFontStyle().size, int(12_dp));
    EXPECT_EQ(name->getPosition(), editorBounds);
    clock.advance(90ms);
    EXPECT_EQ(labelY(*firstLabel, *first), int(8_dp));
    EXPECT_EQ(first->getPadding().left, int(16_dp));
    EXPECT_EQ(first->getPadding().top, int(8_dp));
    EXPECT_EQ(firstLabel->getContentHeight(), int(16_dp));
    EXPECT_EQ(firstLabel->getFontStyle().size, int(12_dp));
    EXPECT_EQ(secondLabel->getContentHeight(), int(24_dp));
    EXPECT_EQ(secondLabel->getFontStyle().size, int(16_dp));
    EXPECT_EQ(name->getContentHeight(), int(24_dp));

    window->onKeyDown(AInput::TAB);
    window->onKeyUp(AInput::TAB);
    uitest::frame();
    clock.advance(67ms);
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);
    clock.advance(41ms);
    EXPECT_NEAR(float(hint->getOpacity()), 41.f / 83.f, 0.01f);
    clock.advance(42ms);
    EXPECT_TRUE(email->hasFocus());
    EXPECT_EQ(firstLabel->getContentHeight(), int(24_dp));
    EXPECT_EQ(firstLabel->getFontStyle().size, int(16_dp));
    EXPECT_EQ(secondLabel->getContentHeight(), int(16_dp));
    EXPECT_EQ(secondLabel->getFontStyle().size, int(12_dp));
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 1.f);
    EXPECT_TRUE(email->getText().empty());

    email->onCharEntered('a');
    uitest::frame();
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);
    EXPECT_EQ(**value, "a");
    name->focus();
    uitest::frame();
    clock.advance(150ms);
    EXPECT_EQ(labelY(*secondLabel, *second), int(8_dp));
}

TEST_F(MaterialDesignTest, TextBindingEchoKeepsMidLineCaretSelectionAndHorizontalScroll) {
    auto window = _new<AWindow>("Echo", 240_dp, 120_dp);
    auto value = _new<AProperty<AString>>("abcdefghijklmnopqrstuvwxy0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    auto field = aui::makeView(material::TextField {
        .modifier = ass::FixedSize { 180_dp, material::layout::FIELD_HEIGHT },
        .label = "Name",
        .value = AUI_REACT(**value),
        .onValueChange = [value](AString text) { *value = std::move(text); },
    });
    show(window, aui::Centered {}, { field });
    uitest::frame();
    auto editor = _cast<AAbstractTextField>(field->getViews().back());
    ASSERT_TRUE(editor);
    window->setFocusedView(editor);
    editor->setSelection(25);
    editor->onCharEntered(U'Я');
    editor->onCharEntered('!');
    EXPECT_EQ(**value, "abcdefghijklmnopqrstuvwxyЯ!0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    EXPECT_EQ(editor->selection(), (ACursorSelectable::Selection { 27, 27 }));
    uitest::frame();
    editor->setSelection({ 25, 27 });
    const auto cursor = editor->getCursorPosition();
    auto& selectable = static_cast<ACursorSelectable&>(*editor);
    const auto start = selectable.getPosByIndex(0);
    ASSERT_LT(start.x, 0);
    editor->setText(**value);
    EXPECT_EQ(editor->selection(), (ACursorSelectable::Selection { 25, 27 }));
    EXPECT_EQ(editor->getCursorPosition(), cursor);
    EXPECT_EQ(selectable.getPosByIndex(0), start);
    *value = "New";
    EXPECT_EQ(editor->getText(), "New");
    EXPECT_EQ(editor->selection(), (ACursorSelectable::Selection { 3, 3 }));
}

TEST_F(MaterialDesignTest, ConstantInputFollowsActualEditsPasteAndExternalChanges) {
    PausedClock clock;
    auto window = _new<AWindow>("Unbound", 300_dp, 180_dp);
    auto field = aui::makeView(material::TextField {
        .label = "Name",
        .value = "",
        .placeholder = "Your name",
    });
    show(window, aui::Centered {}, { field });
    uitest::frame();
    auto editor = _cast<AAbstractTextField>(field->getViews().back());
    ASSERT_TRUE(editor);
    auto label = field->getViews().front();
    auto hint = field->getViews()[1];
    window->setFocusedView(editor);
    clock.advance(150ms);
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 1.f);
    window->setFocusedView(nullptr);
    clock.advance(33ms);
    EXPECT_NEAR(float(hint->getOpacity()), 34.f / 67.f, 0.01f);
    clock.advance(34ms);
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);
    window->setFocusedView(editor);
    clock.advance(150ms);
    editor->onCharEntered('A');
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);
    window->setFocusedView(nullptr);
    clock.advance(150ms);
    EXPECT_EQ(label->getPosition().y, int(material::layout::FIELD_VERTICAL_INSET));

    window->setFocusedView(editor);
    editor->onKeyDown(AInput::BACKSPACE);
    editor->onKeyUp(AInput::BACKSPACE);
    clock.advance(150ms);
    EXPECT_TRUE(editor->empty());
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 1.f);

    editor->paste("Ada");
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);
    window->setFocusedView(nullptr);
    clock.advance(150ms);
    editor->setText("");
    clock.advance(150ms);
    EXPECT_EQ(label->getPosition().y, int(material::layout::FIELD_VERTICAL_INSET * 2.f));
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);
}

TEST_F(MaterialDesignTest, UnlabeledFieldShowsPlaceholderWheneverEmpty) {
    PausedClock clock;
    auto window = _new<AWindow>("Placeholder", 300_dp, 180_dp);
    auto field = aui::makeView(material::TextField {
        .modifier = ass::FixedSize { {}, 72_dp },
        .value = "",
        .placeholder = material::Text { .text = "Your name" },
    });
    show(window, aui::Centered {}, { field });
    uitest::frame();

    ASSERT_EQ(field->getViews().size(), 2u);
    const auto& hint = field->getViews().front();
    const auto editor = _cast<AAbstractTextField>(field->getViews().back());
    ASSERT_TRUE(editor);
    EXPECT_EQ(field->getHeight(), int(72_dp));
    EXPECT_EQ(hint->getPosition().y, (field->getHeight() - hint->getHeight()) / 2);
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 1.f);

    window->setFocusedView(editor);
    clock.advance(150ms);
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 1.f);
    editor->onCharEntered('A');
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);

    window->setFocusedView(nullptr);
    clock.advance(150ms);
    editor->setText("");
    clock.advance(150ms);
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 1.f);
}

TEST_F(MaterialDesignTest, DiscardingTheFieldReleasesItsEditorDuringTransition) {
    _weak<AAbstractTextField> editor;
    {
        auto field = aui::makeView(material::TextField { .label = "Name", .value = "", .placeholder = "Your name" });
        const auto input = _cast<AAbstractTextField>(field->getViews().back());
        editor = input;
        input->onFocusAcquired();
        input->setText("Ada");
    }
    EXPECT_TRUE(editor.expired());
}

TEST_F(MaterialDesignTest, ButtonCaptionAndPaddingBothTransferFocusFromTheEditor) {
    auto window = _new<AWindow>("Focus", 360_dp, 180_dp);
    auto field = aui::makeView(material::TextField { .label = "Name", .value = "" });
    const auto clicks = _new<int>(0);
    auto button = aui::makeView(material::Button { .text = "Apply", .onClick = [clicks] { ++*clicks; } });
    show(window, aui::Vertical {}, { field, button });
    uitest::frame();

    auto editor = _cast<AAbstractTextField>(field->getViews().back());
    ASSERT_TRUE(editor);
    auto press = [&](glm::vec2 point) {
        window->onPointerPressed({ point });
        window->onPointerReleased({ point });
        uitest::frame();
    };
    press(editor->getCenterPointInWindow());
    ASSERT_TRUE(editor->hasFocus());
    window->onCharEntered(U'a');
    press(button->getPositionInWindow() + glm::ivec2(2, 2));
    EXPECT_TRUE(button->hasFocus());
    EXPECT_FALSE(editor->hasFocus());
    window->onCharEntered(U'b');
    EXPECT_EQ(editor->getText(), "a");

    press(editor->getCenterPointInWindow());
    press(button->getCenterPointInWindow());
    EXPECT_TRUE(button->hasFocus());
    window->onCharEntered(U'c');
    EXPECT_EQ(editor->getText(), "a");
    EXPECT_EQ(*clicks, 2);
}

TEST_F(MaterialDesignTest, ButtonsShareInteractionSourceAndReenableExistingContent) {
    auto window = _new<AWindow>("Buttons", 320_dp, 240_dp);
    const auto enabled = _new<AProperty<bool>>(true);
    const auto source = _new<AInteractionSource>();
    auto icon = aui::makeView(material::Icon { .url = ":material/calendar.svg" });
    auto label = aui::makeView(material::Text { .text = "Filled" });
    int clicks = 0;
    auto filled = material::Button {
        .onClick = [&] { ++clicks; },
        .enabled = AUI_REACT(**enabled),
        .interactionSource = source,
    } += {
        icon,
        label,
    };
    auto outlined = aui::makeView(material::OutlinedButton {
        .text = "Outlined",
        .onClick = [&] { ++clicks; },
        .enabled = AUI_REACT(**enabled),
        .interactionSource = source,
    });
    auto text = aui::makeView(material::TextButton {
        .text = "Text",
        .onClick = [&] { ++clicks; },
        .enabled = AUI_REACT(**enabled),
        .interactionSource = source,
    });
    show(window, aui::Vertical {}, { filled, outlined, text });
    uitest::frame();

    const auto outlinedLabel = _cast<ALabel>(By::text("Outlined").one());
    const auto textLabel = _cast<ALabel>(By::text("Text").one());
    ASSERT_TRUE(outlinedLabel && textLabel);
    const auto colors = material::MaterialTheme::colors(*filled);
    EXPECT_EQ(label->textColor(), colors->onPrimary);
    EXPECT_LE(std::abs(icon->getCenterPointInWindow().y - label->getCenterPointInWindow().y), 1);
    EXPECT_EQ(label->getPositionInWindow().x - icon->getPositionInWindow().x - icon->getWidth(),
              int(material::layout::BUTTON_CONTENT_GAP));

    const auto center = filled->getCenterPointInWindow();
    window->onPointerPressed({ center });
    EXPECT_TRUE(source->pressed());
    *enabled = false;
    uitest::frame();
    EXPECT_FALSE(source->pressed());
    window->onPointerReleased({ center });

    auto disabledInk = colors->onSurface;
    disabledInk.a = 0.38f;
    for (const auto& caption : { label, outlinedLabel, textLabel }) {
        EXPECT_EQ(caption->textColor(), disabledInk);
    }
    for (const auto& button : { filled, outlined, text }) {
        EXPECT_FALSE(*button->enabled());
        const auto point = button->getCenterPointInWindow();
        window->onPointerPressed({ point });
        EXPECT_FALSE(source->pressed());
        window->onPointerReleased({ point });
    }
    EXPECT_EQ(clicks, 0);

    *enabled = true;
    uitest::frame();
    EXPECT_EQ(label->textColor(), colors->onPrimary);
    EXPECT_EQ(outlinedLabel->textColor(), colors->primary);
    EXPECT_EQ(textLabel->textColor(), colors->primary);
    for (const auto& button : { filled, outlined, text }) {
        const auto point = button->getCenterPointInWindow();
        window->onPointerPressed({ point });
        EXPECT_TRUE(source->pressed());
        window->onPointerReleased({ point });
        EXPECT_FALSE(source->pressed());
    }
    EXPECT_EQ(clicks, 3);
}

TEST_F(MaterialDesignTest, SelectionControlsRetainSelectionWhenDisabled) {
    auto window = _new<AWindow>("Selection", 320_dp, 160_dp);
    const auto enabled = _new<AProperty<bool>>(false);
    const auto checked = _new<AProperty<bool>>(true);
    const auto selected = _new<AProperty<bool>>(false);
    const auto source = _new<AInteractionSource>();
    auto checkbox = aui::makeView(material::Checkbox {
        .label = "Check",
        .checked = AUI_REACT(**checked),
        .onCheckedChange = [checked](bool value) { *checked = value; },
        .enabled = AUI_REACT(**enabled),
        .interactionSource = source,
    });
    auto radio = aui::makeView(material::RadioButton {
        .label = "Select",
        .selected = AUI_REACT(**selected),
        .onClick = [selected] { *selected = true; },
        .enabled = AUI_REACT(**enabled),
        .interactionSource = source,
    });
    show(window, aui::Vertical {}, { checkbox, radio });
    uitest::frame();

    const auto checkCaption = _cast<ALabel>(By::text("Check").one());
    const auto radioCaption = _cast<ALabel>(By::text("Select").one());
    ASSERT_TRUE(checkCaption && radioCaption);
    const auto colors = material::MaterialTheme::colors(*checkbox);
    auto disabledInk = colors->onSurface;
    disabledInk.a = 0.38f;
    EXPECT_EQ(checkCaption->textColor(), disabledInk);
    EXPECT_EQ(radioCaption->textColor(), disabledInk);

    auto clickControl = [&](const _<AView>& control, bool interactive) {
        const auto point = control->getCenterPointInWindow();
        window->onPointerPressed({ point });
        EXPECT_EQ(source->pressed(), interactive);
        window->onPointerReleased({ point });
        EXPECT_FALSE(source->pressed());
    };
    clickControl(checkbox, false);
    clickControl(radio, false);
    EXPECT_TRUE(**checked);
    EXPECT_FALSE(**selected);

    *enabled = true;
    uitest::frame();
    EXPECT_EQ(checkCaption->textColor(), colors.content());
    EXPECT_EQ(radioCaption->textColor(), colors.content());
    clickControl(checkbox, true);
    clickControl(radio, true);
    EXPECT_FALSE(**checked);
    EXPECT_TRUE(**selected);
}

TEST_F(MaterialDesignTest, TypographyAndPaletteInheritIndependentlyAndUpdateExistingViews) {
    using namespace material;
    auto window = _new<AWindow>("Typography", 400_dp, 360_dp);
    auto typography = _new<AProperty<Typography>>();
    auto defaultText = aui::makeView(Text { .text = "Body" });
    auto headline = aui::makeView(Text { .text = "Headline", .style = &Typography::headlineSmall });
    auto explicitText = aui::makeView(Text { .text = "Explicit", .style = typography::BODY_MEDIUM });
    auto button = aui::makeView(Button { .text = "Apply" });
    auto checkbox = aui::makeView(Checkbox { .label = "Remember", .checked = false });
    auto field = aui::makeView(TextField { .label = "Name", .value = "Ada", .placeholder = "Your name" });
    auto preview = MaterialTheme { .colorScheme = DARK } += {
        MaterialTheme { .typography = AUI_REACT(**typography) } += {
            aui::Vertical {} += {
                MaterialTheme { .colorScheme = LIGHT } += { defaultText, },
                headline,
                explicitText,
                button,
                checkbox,
                field,
            },
        },
    };
    show(window, aui::Centered {}, { preview });
    uitest::frame();

    const auto buttonLabel = _cast<ALabel>(By::text("Apply").one());
    const auto checkboxLabel = _cast<ALabel>(By::text("Remember").one());
    const auto fieldLabel = _cast<ALabel>(By::text("Name").one());
    const auto editor = _cast<AAbstractTextField>(field->getViews().back());
    ASSERT_TRUE(buttonLabel && checkboxLabel && fieldLabel && editor);
    EXPECT_EQ(headline->textColor(), DARK.onSurface);
    EXPECT_EQ(defaultText->textColor(), LIGHT.onSurface);
    EXPECT_FLOAT_EQ(headline->getFontStyle().size, typography::HEADLINE_SMALL.size.getValuePx());

    const auto replacement = Typography {
        .headlineSmall = { 20_pt, 26_pt, 0_pt },
        .bodyLarge = { 14_pt, 20_pt, 0.375_pt },
        .bodySmall = { 10_pt, 14_pt, 0.3_pt },
        .labelLarge = { 13_pt, 17_pt, 0.075_pt, typography::MEDIUM },
    };
    *typography = replacement;
    uitest::frame();

    EXPECT_FLOAT_EQ(defaultText->getFontStyle().size, replacement.bodyLarge.size.getValuePx());
    EXPECT_FLOAT_EQ(headline->getFontStyle().size, replacement.headlineSmall.size.getValuePx());
    EXPECT_FLOAT_EQ(explicitText->getFontStyle().size, typography::BODY_MEDIUM.size.getValuePx());
    EXPECT_FLOAT_EQ(buttonLabel->getFontStyle().size, replacement.labelLarge.size.getValuePx());
    EXPECT_FLOAT_EQ(checkboxLabel->getFontStyle().size, replacement.bodyLarge.size.getValuePx());
    EXPECT_FLOAT_EQ(fieldLabel->getFontStyle().size, replacement.bodySmall.size.getValuePx());
    EXPECT_FLOAT_EQ(editor->getFontStyle().size, replacement.bodyLarge.size.getValuePx());
    EXPECT_EQ(editor->getText(), "Ada");
}
TEST_F(MaterialDesignTest, TextFieldReadOnlyPreservesFocusButDisabledReleasesIt) {
    auto window = _new<AWindow>("Field input states", 320_dp, 180_dp);
    window->setFocusNextViewOnTab(true);
    const auto enabled = _new<AProperty<bool>>(true);
    const auto readOnly = _new<AProperty<bool>>(true);
    const auto value = _new<AProperty<AString>>("Ada");
    const auto source = _new<AInteractionSource>();
    int changes = 0;
    auto field = aui::makeView(material::TextField {
        .label = "Name",
        .value = AUI_REACT(**value),
        .onValueChange = [&](AString text) {
            ++changes;
            *value = std::move(text);
        },
        .isError = true,
        .enabled = AUI_REACT(**enabled),
        .readOnly = AUI_REACT(**readOnly),
        .interactionSource = source,
    });
    auto other = aui::makeView(material::TextField { .value = "Other" });
    show(window, aui::Vertical {}, { field, other });
    uitest::frame();
    const auto editor = _cast<AAbstractTextField>(field->getViews().back());
    const auto otherEditor = _cast<AAbstractTextField>(other->getViews().back());
    const auto label = _cast<ALabel>(By::text("Name").one());
    ASSERT_TRUE(editor && otherEditor && label);
    const auto colors = material::MaterialTheme::colors(*field);

    auto clickField = [&] {
        const auto point = editor->getCenterPointInWindow();
        window->onPointerPressed({ point });
        window->onPointerReleased({ point });
        uitest::frame();
    };
    clickField();
    ASSERT_TRUE(editor->hasFocus());
    EXPECT_TRUE(source->focused());
    EXPECT_FALSE(editor->wantsTouchscreenKeyboard());
    editor->setSelection({ 0, 3 });
    EXPECT_TRUE(editor->hasSelection());
    window->onCharEntered(U'X');
    editor->paste("Grace");
    window->onKeyDown(AInput::BACKSPACE);
    window->onKeyUp(AInput::BACKSPACE);
    EXPECT_EQ(editor->selection(), (ACursorSelectable::Selection { 0, 3 }));
    EXPECT_EQ(editor->getText(), "Ada");
    EXPECT_EQ(changes, 0);

    *readOnly = false;
    uitest::frame();
    EXPECT_TRUE(editor->hasFocus());
    EXPECT_TRUE(editor->wantsTouchscreenKeyboard());
    editor->setSelection(3);
    window->onCharEntered(U'!');
    EXPECT_EQ(**value, "Ada!");
    EXPECT_EQ(changes, 1);

    *enabled = false;
    uitest::frame();
    EXPECT_FALSE(editor->hasFocus());
    EXPECT_FALSE(source->focused());
    EXPECT_FALSE(editor->wantsTouchscreenKeyboard());
    auto disabledInk = colors->onSurface;
    disabledInk.a = 0.38f;
    EXPECT_EQ(label->textColor(), disabledInk);
    EXPECT_EQ(editor->textColor(), disabledInk);
    clickField();
    EXPECT_FALSE(editor->hasFocus());
    window->onCharEntered(U'X');
    EXPECT_EQ(editor->getText(), "Ada!");
    EXPECT_EQ(changes, 1);
    *value = "Grace";
    EXPECT_EQ(editor->getText(), "Grace");

    window->onKeyDown(AInput::TAB);
    window->onKeyUp(AInput::TAB);
    uitest::frame();
    EXPECT_TRUE(otherEditor->hasFocus());
    EXPECT_FALSE(source->focused());

    *enabled = true;
    uitest::frame();
    clickField();
    EXPECT_TRUE(editor->hasFocus());
    EXPECT_TRUE(source->focused());
    EXPECT_EQ(editor->textColor(), colors->onSurface);
}
}   // namespace
