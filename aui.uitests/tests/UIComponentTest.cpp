// SPDX-License-Identifier: MPL-2.0
#include <AUI/UITest.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ARadioButton.h>
#include <AUI/View/ATextField.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/SolidFill.h>

namespace {
namespace kit {
struct Panel {
    aui::contract::In<aui::Modifier> modifier;
    AString title;

    static _<AViewContainer> render(Panel p, aui::Children content = {}) {
        content.insert(content.begin(), aui::Label { {}, std::move(p.title) });
        return aui::makeView(aui::Vertical { std::move(p.modifier) }, std::move(content));
    }
};

struct Badge {};

aui::Modifier operator|(aui::Modifier modifier, Badge) {
    return std::move(modifier) | ass::Padding { 8_dp } | ass::SolidFill { AColor::GREEN };
}

struct MissingDefault {
    aui::contract::In<aui::Modifier> modifier;
    static _<AView> render(MissingDefault, aui::Children);
};

struct WrongReturn {
    aui::contract::In<aui::Modifier> modifier;
    static int render(WrongReturn);
};

struct BadRender {
    aui::contract::In<aui::Modifier> modifier;
    _<AView> render(BadRender);
};
}   // namespace kit

static_assert(aui::Component<aui::Label>);
static_assert(!aui::Container<aui::Label>);
static_assert(aui::Container<aui::Button>);
static_assert(aui::Container<kit::Panel>);
static_assert(!aui::Component<kit::BadRender>);
static_assert(!aui::Component<AView>);
static_assert(!aui::Component<kit::MissingDefault>);
static_assert(!aui::Component<kit::WrongReturn>);

class UIComponentTest : public testing::UITest {};

TEST_F(UIComponentTest, CustomContainer) {
    using aui::operator+=;
    auto button = aui::Button {} += {
        aui::Label { {}, "Save" },
    };
    auto panel = kit::Panel { .title = "Actions" } += {
        button,
        aui::Label { .text = "Cancel" },
    };
    ASSERT_EQ(panel->getViews().size(), 3);
    EXPECT_EQ(*_cast<ALabel>(panel->getViews()[0])->text(), "Actions");
    EXPECT_EQ(panel->getViews()[1], button);
    EXPECT_EQ(*_cast<ALabel>(panel->getViews()[2])->text(), "Cancel");
    ASSERT_EQ(button->getViews().size(), 1);
    EXPECT_EQ(*_cast<ALabel>(button->getViews().front())->text(), "Save");
}

TEST_F(UIComponentTest, ChildListIsEvaluatedBeforeParent) {
    AString order;
    auto record = [&](const char* name) {
        order += name;
        return AString(name);
    };
    using aui::operator+=;
    auto panel = kit::Panel { .title = record("P") } += {
        aui::Label { .text = record("A") },
        aui::Label { .text = record("B") },
    };
    EXPECT_EQ(order, "ABP");
    EXPECT_EQ(panel->getViews().size(), 3);
}

TEST_F(UIComponentTest, CustomModifierSurvivesTemporary) {
    auto state = _new<AProperty<int>>(1);
    auto label = aui::makeView(aui::Label {
        .modifier = aui::Modifier {} | ass::Padding { 2_dp } | kit::Badge {},
        .text = AUI_REACT("{}"_format(**state)),
    });
    EXPECT_EQ(label->getPadding().left, int(8_dp));
    EXPECT_EQ(*label->text(), "1");
    *state = 2;
    EXPECT_EQ(*label->text(), "2");
}

static_assert(std::default_initializable<aui::contract::In<aui::Modifier>>);
static_assert(!std::default_initializable<aui::contract::In<bool>>);
static_assert(sizeof(aui::Modifier) <= 2 * sizeof(void*));

TEST_F(UIComponentTest, EmptyModifierAndStandaloneProperty) {
    aui::contract::In<aui::Modifier> empty;
    EXPECT_TRUE(empty->empty());
    auto view = aui::makeView(aui::View { .modifier = kit::Badge {} });
    EXPECT_EQ(view->getPadding().left, int(8_dp));
}

TEST_F(UIComponentTest, ReusingAChainPreservesItsOriginalProperties) {
    const aui::Modifier base = ass::Padding { 2_px };
    const aui::Modifier badge = kit::Badge {};
    auto decorated = aui::makeView(aui::View { .modifier = base | badge });
    auto plain = aui::makeView(aui::View { .modifier = base });
    auto reversed = aui::makeView(aui::View { .modifier = badge | base });
    EXPECT_EQ(decorated->getPadding().left, int(8_dp));
    EXPECT_EQ(plain->getPadding().left, 2);
    EXPECT_EQ(reversed->getPadding().left, 2);
}

TEST_F(UIComponentTest, ReactiveModifierKeepsTheSameView) {
    auto expanded = _new<AProperty<bool>>(false);
    auto view = aui::makeView(aui::View {
        .modifier = AUI_REACT(aui::Modifier {} | ass::Padding { **expanded ? 10_px : 2_px }),
    });
    EXPECT_EQ(view->getPadding().left, 2);
    *expanded = true;
    EXPECT_EQ(view->getPadding().left, 10);
    AWeakArc<AView> weak = view;
    view = nullptr;
    EXPECT_TRUE(weak.expired());
    *expanded = false;
}

TEST_F(UIComponentTest, ReactiveBackgroundReplacesButtonFill) {
    auto window = _new<AWindow>();
    auto color = _new<AProperty<AColor>>(AColor::GREEN);
    auto button = aui::makeView(aui::Button {
        .modifier = AUI_REACT(aui::Modifier {} | ass::SolidFill { **color }),
    });
    aui::setContent(*window, button);
    window->show();
    By::value(button).check(pixelColorAt({ 0.5f, 0.5f }, AColor::GREEN));
    *color = AColor::RED;
    uitest::frame();
    By::value(button).check(pixelColorAt({ 0.5f, 0.5f }, AColor::RED));
}

TEST_F(UIComponentTest, FocusThroughBaseView) {
    auto window = _new<AWindow>();
    window->show();
    /// [componentFocus]
    auto name = _new<AProperty<AString>>();
    _<AView> field = aui::TextField {
        .text = AUI_REACT(**name),
        .onTextChanged = [name](AString text) { *name = std::move(text); },
    };
    _<AView> button = aui::Button { .onClick = [field] { field->focus(); } } += {
        aui::Label { .text = "Edit name" },
    };
    aui::setContent(*window, aui::Vertical {} += {
        field,
        button,
    });
    /// [componentFocus]
    button->focus();
    By::text("Edit name").perform(click());
    EXPECT_TRUE(field->hasFocus());
    field->onCharEntered('A');
    EXPECT_EQ(**name, "A");
}

TEST_F(UIComponentTest, RadioClickOnlyFollowsUserInput) {
    auto window = _new<AWindow>();
    auto selected = _new<AProperty<bool>>(false);
    int clicks = 0;
    auto radio = aui::RadioButton {
        .checked = AUI_REACT(**selected),
        .onClick = [&] {
            ++clicks;
            *selected = true;
        },
    } += {
        aui::Label { .text = "Pick" },
    };
    aui::setContent(*window, radio);
    window->show();
    *selected = true;
    *selected = false;
    EXPECT_EQ(clicks, 0);
    By::value(radio).perform(click());
    EXPECT_EQ(clicks, 1);
    EXPECT_TRUE(**selected);
}

TEST_F(UIComponentTest, RootFillsTheAvailableSpace) {
    auto host = _new<AViewContainer>();
    auto canvas = aui::makeView(aui::View { .modifier = ass::Expanding {} });
    aui::setContent(*host, aui::Vertical {} += {
        aui::Label { .text = "Toolbar" },
        canvas,
    });
    host->layout({ 0, 0 }, { 300, 200 });
    EXPECT_EQ(canvas->getWidth(), 300);
    EXPECT_EQ(canvas->getHeight() + canvas->getPosition().y, 200);
}

TEST_F(UIComponentTest, RootKeepsModifier) {
    using namespace ass;
    auto window = _new<AWindow>();
    auto root = aui::Vertical { .modifier = Modifier {} | Padding { 16_dp } | SolidFill { AColor::RED } } += {
        aui::Label { .text = "Hello" },
    };
    aui::setContent(*window, root);
    window->show();
    ASSERT_EQ(window->getViews().size(), 1);
    EXPECT_EQ(window->getViews().front(), root);
    EXPECT_EQ(root->getPadding().left, int(16_dp));
}
}   // namespace

TEST_F(UIComponentTest, ReactivePaintOnlyRedrawsTheCurrentBranch) {
    using namespace ass;
    auto first = _new<AProperty<AColor>>(AColor::GREEN);
    auto second = _new<AProperty<AColor>>(AColor::BLUE);
    auto alternate = _new<AProperty<bool>>(false);
    auto paints = _new<int>(0);
    int applications = 0;
    Modifier frame;
    frame.then([&](AView&) { ++applications; });
    auto fill = Modifier {} | AUI_REACT(SolidFill { (++*paints, **alternate ? **second : **first) });
    auto view = aui::makeView(aui::View { .modifier = frame | fill | Padding { 6_px } });
    view->setFixedSize({ 64, 64 });
    auto window = _new<AWindow>("Reactive paint", 64_px, 64_px);
    aui::setContent(*window, view);
    window->show();
    By::value(view).check(pixelColorAt({ 0.5f, 0.5f }, AColor::GREEN));
    const auto initial = applications;
    *first = AColor::RED;
    uitest::frame();
    By::value(view).check(pixelColorAt({ 0.5f, 0.5f }, AColor::RED));
    *alternate = true;
    uitest::frame();
    By::value(view).check(pixelColorAt({ 0.5f, 0.5f }, AColor::BLUE));
    EXPECT_EQ(applications, initial);
    EXPECT_FALSE(first->changed);
    EXPECT_TRUE(second->changed);
    view->setModifier(SolidFill { AColor::GREEN });
    EXPECT_FALSE(second->changed);
    EXPECT_FALSE(alternate->changed);
    const auto count = *paints;
    *second = AColor::RED;
    uitest::frame();
    EXPECT_EQ(*paints, count);
    By::value(view).check(pixelColorAt({ 0.5f, 0.5f }, AColor::GREEN));
}

TEST_F(UIComponentTest, ReactiveFontSizeRemeasuresTheSameLabel) {
    auto floating = _new<AProperty<bool>>(false);
    auto label = aui::makeView(aui::Label {
        .modifier = AUI_REACT(aui::Modifier {} | ass::FontSize { **floating ? 9_pt : 12_pt }),
        .text = "Full name",
    });
    auto window = _new<AWindow>();
    aui::setContent(*window, label);
    window->show();
    uitest::frame();
    const auto normal = label->measure(AConstraints {});
    *floating = true;
    uitest::frame();
    EXPECT_LT(label->measure(AConstraints {}).x, normal.x);
    EXPECT_LT(label->measure(AConstraints {}).y, normal.y);
    *floating = false;
    uitest::frame();
    EXPECT_EQ(label->measure(AConstraints {}), normal);
}

TEST_F(UIComponentTest, ReplacingModifierDuringPaintReleasesTheObserverAfterTheFrame) {
    using namespace ass;
    auto color = _new<AProperty<AColor>>(AColor::RED);
    auto paints = _new<int>(0);
    auto style = Modifier {} | AUI_REACT(SolidFill { **color });
    style.renderBehind([paints](Modifier::RenderCtx ctx) {
        ++*paints;
        ctx.view->setModifier(SolidFill { AColor::GREEN });
    });
    auto view = aui::makeView(aui::View { .modifier = std::move(style) });
    view->setFixedSize({ 64, 64 });
    auto window = _new<AWindow>("Paint", 64_px, 64_px);
    aui::setContent(*window, view);
    window->show();
    uitest::frame();
    uitest::frame();
    EXPECT_EQ(*paints, 1);
    EXPECT_FALSE(color->changed);
    By::value(view).check(pixelColorAt({ 0.5f, 0.5f }, AColor::GREEN));
}

TEST_F(UIComponentTest, RemovingTextModifierRevealsTheCurrentStyle) {
    using namespace ass;
    auto label = aui::makeView(aui::Label { .text = "Size" });
    label->setCustomStyle({ FontSize { 14_px }, Padding { 2_px } });
    label->ensureAssUpdated();
    label->setModifier(Modifier {} | FontSize { 18_px } | Padding { 6_px });
    label->setCustomStyle({ FontSize { 16_px }, Padding { 4_px } });
    label->ensureAssUpdated();
    EXPECT_EQ(label->getFontStyle().size, 18u);
    EXPECT_EQ(label->getPadding().left, 6);
    label->setModifier({});
    EXPECT_EQ(label->getFontStyle().size, 16u);
    EXPECT_EQ(label->getPadding().left, 4);
}
