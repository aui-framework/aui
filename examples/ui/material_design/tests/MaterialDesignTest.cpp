// SPDX-License-Identifier: MPL-2.0
#include "../material/Button.h"
#include "../material/Selection.h"
#include "../material/TextField.h"
#include <AUI/Animator/AAnimationClock.h>
#include <AUI/Platform/AFontManager.h>
#include <AUI/Test/UI/ScreenshotAnalyzer.h>
#include <AUI/UITest.h>
#include <array>

namespace {
using MaterialDesignTest = testing::UITest;
using aui::operator+=;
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

TEST_F(MaterialDesignTest, EmbeddedRobotoFacesCoverCyrillic) {
    using namespace material::typography;
    auto window = _new<AWindow>("Roboto", 320_dp, 180_dp);
    aui::Children controls {
        material::TextField { .label = "Имя", .text = "Алёна" },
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
    auto field = aui::makeView(material::TextField { .label = "Name", .text = "Ada" });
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
        clock.advance(231ms);
        EXPECT_FLOAT_EQ(sampleRed(inside), idle);
    }
}

TEST_F(MaterialDesignTest, ButtonsHaveSeparateHandlersAndLargeTouchTargets) {
    auto window = _new<AWindow>("Buttons", 320_dp, 160_dp);
    const auto clicks = _new<int>(0);
    auto add = aui::makeView(material::Button { .text = "Add", .onClick = [clicks] { ++*clicks; } });
    auto buttons = aui::Horizontal {} += {
        add,
        material::Button {
            .text = "Reset",
            .style = material::Button::Style::OUTLINED,
            .onClick = [clicks] { *clicks = 0; },
        },
    };
    show(window, aui::Centered {}, { buttons });
    By::text("Add").perform(click());
    By::text("Add").perform(click());
    EXPECT_EQ(*clicks, 2);
    EXPECT_EQ(add->getHeight(), int(material::layout::TOUCH_TARGET));
    EXPECT_EQ(add->getViews().front()->getHeight(), int(material::layout::BUTTON_HEIGHT));
    By::text("Reset").perform(click());
    EXPECT_EQ(*clicks, 0);
}

TEST_F(MaterialDesignTest, ButtonsMatchComposeDesktopWhenMovingBetweenDisplayScales) {
    auto window = _new<AWindow>("DPI", 800_px, 240_px);
    auto clear = aui::makeView(material::Button { .text = "Clear", .style = material::Button::Style::OUTLINED });
    auto reserve = aui::makeView(material::Button { .text = "Reserve spot" });
    show(window, aui::Horizontal {}, { clear, reserve });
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

TEST_F(MaterialDesignTest, TextFieldKeepsLabelOutsideEditableText) {
    auto window = _new<AWindow>("Field", 260_dp, 120_dp);
    auto value = _new<AProperty<AString>>();
    auto field = aui::makeView(material::TextField {
        .label = "Name",
        .text = AUI_REACT(**value),
        .onTextChanged = [value](AString name) { *value = std::move(name); },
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
        .text = "",
        .inputAction = ATextInputActionIcon::NEXT,
    });
    auto value = _new<AProperty<AString>>();
    auto second = aui::makeView(material::TextField {
        .label = "Email",
        .text = AUI_REACT(**value),
        .onTextChanged = [value](AString text) { *value = std::move(text); },
        .inputType = ATextInputType::EMAIL,
        .inputAction = ATextInputActionIcon::DONE,
        .placeholder = "name@example.com",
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

    auto firstLabel = _cast<ALabel>(first->getViews().front());
    auto secondLabel = _cast<ALabel>(second->getViews().front());
    ASSERT_TRUE(firstLabel && secondLabel);
    ASSERT_EQ(second->getViews().size(), 3u);
    auto hint = second->getViews()[1];
    EXPECT_FLOAT_EQ(float(hint->getOpacity()), 0.f);

    const int startY = firstLabel->getPosition().y;
    EXPECT_EQ(startY, int(16_dp));
    const auto editorBounds = name->getPosition();
    clock.advance(60ms);
    EXPECT_LT(firstLabel->getPosition().y, startY);
    EXPECT_GT(firstLabel->getPosition().y, int(8_dp));
    EXPECT_LT(firstLabel->getFontStyle().size, int(16_dp));
    EXPECT_GT(firstLabel->getFontStyle().size, int(12_dp));
    EXPECT_EQ(name->getPosition(), editorBounds);
    clock.advance(90ms);
    EXPECT_EQ(firstLabel->getPosition().y, int(8_dp));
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
    EXPECT_EQ(secondLabel->getPosition().y, int(8_dp));
}

TEST_F(MaterialDesignTest, TextBindingEchoKeepsMidLineCaretSelectionAndHorizontalScroll) {
    auto window = _new<AWindow>("Echo", 240_dp, 120_dp);
    auto value = _new<AProperty<AString>>("abcdefghijklmnopqrstuvwxy0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    auto field = aui::makeView(material::TextField {
        .modifier = ass::FixedSize { 180_dp, material::layout::FIELD_HEIGHT },
        .label = "Name",
        .text = AUI_REACT(**value),
        .onTextChanged = [value](AString text) { *value = std::move(text); },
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
        .text = "",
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

TEST_F(MaterialDesignTest, DiscardingTheFieldReleasesItsEditorDuringTransition) {
    _weak<AAbstractTextField> editor;
    {
        auto field = aui::makeView(material::TextField { .label = "Name", .text = "", .placeholder = "Your name" });
        const auto input = _cast<AAbstractTextField>(field->getViews().back());
        editor = input;
        input->onFocusAcquired();
        input->setText("Ada");
    }
    EXPECT_TRUE(editor.expired());
}

TEST_F(MaterialDesignTest, ButtonCaptionAndPaddingPreserveEditorInput) {
    auto window = _new<AWindow>("Focus", 360_dp, 180_dp);
    auto field = aui::makeView(material::TextField { .label = "Name", .text = "" });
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
    EXPECT_TRUE(editor->hasFocus());
    window->onCharEntered(U'b');
    EXPECT_EQ(editor->getText(), "ab");

    press(button->getCenterPointInWindow());
    EXPECT_TRUE(editor->hasFocus());
    window->onCharEntered(U'c');
    EXPECT_EQ(editor->getText(), "abc");
    EXPECT_EQ(*clicks, 2);
}
}   // namespace
