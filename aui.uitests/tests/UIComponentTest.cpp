// SPDX-License-Identifier: MPL-2.0
#include <AUI/UITest.h>
#include <AUI/View/AButton.h>
#include <AUI/View/ATextField.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/BackgroundSolidV2.h>

namespace {
namespace kit {
struct Panel {
    aui::ModifierArg modifier;
    AString title;

    static _<AViewContainer> render(Panel p, aui::Children content = {}) {
        content.insert(content.begin(), aui::Label { {}, std::move(p.title) });
        return aui::makeView(aui::Vertical { std::move(p.modifier) }, std::move(content));
    }
};

struct Badge {};

aui::Modifier operator|(aui::Modifier modifier, Badge) {
    return std::move(modifier) | ass::Padding { 8_dp } | ass::BackgroundSolidV2 { AColor::GREEN };
}

struct MissingDefault {
    aui::ModifierArg modifier;
    static _<AView> render(MissingDefault, aui::Children);
};

struct WrongReturn {
    aui::ModifierArg modifier;
    static int render(WrongReturn);
};

struct BadRender {
    aui::ModifierArg modifier;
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

TEST_F(UIComponentTest, RootKeepsModifier) {
    using namespace ass;
    auto window = _new<AWindow>();
    auto root = aui::Vertical { .modifier = Modifier {} | Padding { 16_dp } | BackgroundSolidV2 { AColor::RED } } += {
        aui::Label { .text = "Hello" },
    };
    aui::setContent(*window, root);
    window->show();
    ASSERT_EQ(window->getViews().size(), 1);
    EXPECT_EQ(window->getViews().front(), root);
    EXPECT_EQ(root->getPadding().left, int(16_dp));
}
}   // namespace
