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

#include <AUI/UITest.h>
#include <AUI/Action/AMenu.h>
#include <AUI/Action/MenuProvider/IMenuProvider.h>
#include <AUI/Platform/AImeConnection.h>
#include <AUI/Platform/APlatform.h>
#include <AUI/Util/ARaiiHelper.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/ATextArea.h>
#include <AUI/View/ATextField.h>
#include <functional>

using namespace ass;
using namespace declarative;

namespace {

enum class EditorKind { FIELD, AREA };

class MenuPlatform final : public APlatform {
public:
    void setClipboardText(const AString& text) override { mClipboard = text; }
    AString getClipboardText() override { return mClipboard; }
    AMessageBox::ResultButton messageBoxShow(
        AWindow*, const AString&, const AString&, AMessageBox::Icon, AMessageBox::Button) override {
        ADD_FAILURE() << "Unexpected message box while composing an editor menu";
        return {};
    }

private:
    AString mClipboard;
};

template<typename Editor>
class MenuEditor : public Editor {
public:
    AMenuModel menu() {
        // UITest has no native display. Query clipboard availability without touching the user's clipboard.
        APlatform::init(std::make_unique<MenuPlatform>());
        AUI_DEFER { APlatform::init(nullptr); };
        return this->composeContextMenu();
    }
};

struct PickerState {
    unsigned shown = 0;
    unsigned cancelled = 0;
    std::function<void()> onShow;
    std::function<void()> onCancel;
};

// Exercises editor/connection policy only. Real GTK chooser input is covered by the native acceptance run.
class ControlledPicker final : public AImeConnection::IServer {
public:
    explicit ControlledPicker(_<PickerState> state) : mState(std::move(state)) {}
    void cancel() override {
        ++mState->cancelled;
        if (mState->onCancel) {
            mState->onCancel();
        }
    }
    void focusOut() override {}
    void updateCaret(ARect<int>) override {}
    bool supportsEmojiPicker() const override { return true; }
    bool showEmojiPicker() override {
        ++mState->shown;
        if (mState->onShow) {
            mState->onShow();
        }
        return true;
    }

private:
    _<PickerState> mState;
};

class MenuState final : public IMenuProvider {
public:
    void createMenu(const AVector<AMenuItem>&) override { open = true; }
    void closeMenu() override { open = false; }
    bool isOpen() override { return open; }
    bool open = false;
};

AOptional<AMenuItem> emojiAction(const AMenuModel& menu) {
    for (const auto& item : menu) {
        for (const auto key : item.shortcut.getKeys()) {
            if (key == AInput::SEMICOLON) {
                return item;
            }
        }
    }
    return std::nullopt;
}

void pressSemicolon(const _<AView>& view, AInput::Key control = AInput::LCONTROL,
                    AOptional<AInput::Key> extra = std::nullopt) {
    AInput::overrideStateForTesting(control, true);
    if (extra) {
        AInput::overrideStateForTesting(*extra, true);
    }
    AUI_DEFER {
        AInput::overrideStateForTesting(control, false);
        if (extra) {
            AInput::overrideStateForTesting(*extra, false);
        }
    };
    view->onKeyDown(AInput::SEMICOLON);
    view->onKeyUp(AInput::SEMICOLON);
}

class UIEmojiPicker : public testing::UITest, public testing::WithParamInterface<EditorKind> {
protected:
    void SetUp() override {
        UITest::SetUp();
        if (GetParam() == EditorKind::FIELD) {
            auto field = _new<MenuEditor<ATextField>>();
            mView = field;
            mMenu = [field] { return field->menu(); };
        } else {
            auto area = _new<MenuEditor<ATextArea>>();
            mView = area;
            mMenu = [area] { return area->menu(); };
        }
        mEditor = dynamic_cast<AAbstractTypeable*>(mView.get());
        mView->setCustomStyle({ FixedSize { 400_px, 120_px } });
        mWindow = _new<AWindow>();
        mWindow->setContents(Vertical { mView, });
        mWindow->setSize({ 500, 300 });
        mWindow->show();
        uitest::frame();
        mView->focus();
        uitest::frame();
        mEditor->setText("ab中🙂cd");
        mEditor->setSelection({ 4, 2 });
        AObject::connect(mEditor->textChanging, mView, [this](const AString&) { ++mChanging; });
        mConnection = AImeConnection::create(_<AImeConnection::IClient>(mView, mEditor));
    }

    void TearDown() override {
        mConnection->finish();
        AMenu::setGlobalProvider(nullptr);
        UITest::TearDown();
    }

    void installPicker() {
        mConnection->setServer(std::make_unique<ControlledPicker>(mState));
    }

    _<AView> mView;
    AAbstractTypeable* mEditor = nullptr;
    _<AWindow> mWindow;
    _<AImeConnection> mConnection;
    _<PickerState> mState = _new<PickerState>();
    std::function<AMenuModel()> mMenu;
    unsigned mChanging = 0;
};

TEST_P(UIEmojiPicker, UnsupportedAdapterDoesNotAdvertiseOrCancelComposition) {
    mConnection->preedit({ U"ni", 2, {} });
    EXPECT_FALSE(mConnection->supportsEmojiPicker());
    EXPECT_FALSE(emojiAction(mMenu()));
    EXPECT_FALSE(mConnection->showEmojiPicker());
    pressSemicolon(mView);
    EXPECT_TRUE(mEditor->isComposing());
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    const auto surrounding = mConnection->surrounding();
    ASSERT_TRUE(surrounding);
    EXPECT_EQ(surrounding->cursor, 4u);
    EXPECT_EQ(surrounding->anchor, 2u);
    EXPECT_EQ(mChanging, 0u);
}

TEST_P(UIEmojiPicker, MenuClosesBeforeOpeningPickerForOriginalEditor) {
    installPicker();
    auto provider = std::make_unique<MenuState>();
    AMenu::setGlobalProvider(std::move(provider));
    const auto menu = mMenu();
    auto action = emojiAction(menu);
    ASSERT_TRUE(action);
    ASSERT_TRUE(action->enabled);
    AMenu::show(menu);
    ASSERT_TRUE(AMenu::isOpen());
    mState->onShow = [this] {
        EXPECT_FALSE(AMenu::isOpen());
        EXPECT_EQ(mWindow->getFocusedView(), mView);
        EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
        const auto surrounding = mConnection->surrounding();
        ASSERT_TRUE(surrounding);
        EXPECT_EQ(surrounding->cursor, 4u);
        EXPECT_EQ(surrounding->anchor, 2u);
    };
    action->onAction();
    uitest::frame();
    EXPECT_EQ(mState->shown, 1u);
    EXPECT_EQ(mChanging, 0u);
}

TEST_P(UIEmojiPicker, ShortcutSupportsEitherControlButNotOtherModifiers) {
    installPicker();
    mView->onKeyDown(AInput::SEMICOLON);
    EXPECT_EQ(mState->shown, 0u);
    for (auto modifier : { AInput::LSHIFT, AInput::RSHIFT, AInput::LALT, AInput::RALT,
                           AInput::LSYSTEM, AInput::RSYSTEM }) {
        pressSemicolon(mView, AInput::LCONTROL, modifier);
    }
    EXPECT_EQ(mState->shown, 0u);
    pressSemicolon(mView);
    pressSemicolon(mView, AInput::RCONTROL);
    EXPECT_EQ(mState->shown, 2u);
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mChanging, 0u);
}

TEST_P(UIEmojiPicker, SelectedEmojiReplacesUnicodeSelectionThroughNormalCommit) {
    installPicker();
    ASSERT_TRUE(mConnection->showEmojiPicker());
    ASSERT_TRUE(mConnection->commit("👩‍💻"));
    EXPECT_EQ(mEditor->getText(), "ab👩‍💻cd");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 5, 5 }));
    EXPECT_EQ(mChanging, 1u);
}

TEST_P(UIEmojiPicker, CancelAndReopenPreserveCommittedTextAndSelectionDirection) {
    installPicker();
    mConnection->preedit({ U"ni", 2, {} });
    ASSERT_TRUE(mConnection->showEmojiPicker());
    EXPECT_FALSE(mEditor->isComposing());
    mConnection->cancel();
    ASSERT_TRUE(mConnection->showEmojiPicker());
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    const auto surrounding = mConnection->surrounding();
    ASSERT_TRUE(surrounding);
    EXPECT_EQ(surrounding->cursor, 4u);
    EXPECT_EQ(surrounding->anchor, 2u);
    EXPECT_EQ(mChanging, 0u);
}

TEST_P(UIEmojiPicker, RejectedEmojiDoesNotEraseSelectedText) {
    installPicker();
    mEditor->setMaxTextLength(6);
    ASSERT_TRUE(mConnection->showEmojiPicker());
    EXPECT_FALSE(mConnection->commit("👩‍💻"));
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 2, 4 }));
    EXPECT_EQ(mChanging, 0u);
}

TEST_P(UIEmojiPicker, FocusChangeRejectsOldPickerCommitWithoutRetargeting) {
    installPicker();
    ASSERT_TRUE(mConnection->showEmojiPicker());
    auto other = _new<ATextField>();
    other->setText("other editor");
    mWindow->addView(other);
    other->focus();
    uitest::frame();
    EXPECT_FALSE(mConnection->supportsEmojiPicker());
    EXPECT_FALSE(mConnection->showEmojiPicker());
    EXPECT_FALSE(mConnection->commit("🙂"));
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(other->getText(), "other editor");
}

TEST_P(UIEmojiPicker, ReentrantFinishDuringNativeResetDoesNotOpenChooser) {
    installPicker();
    mState->onCancel = [this] { mConnection->finish(); };
    EXPECT_FALSE(mConnection->showEmojiPicker());
    EXPECT_EQ(mState->shown, 0u);
    EXPECT_FALSE(mConnection->commit("🙂"));
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
}

INSTANTIATE_TEST_SUITE_P(TextEditors, UIEmojiPicker, testing::Values(EditorKind::FIELD, EditorKind::AREA));

class UIEmojiPickerField : public testing::UITest {};

TEST_F(UIEmojiPickerField, ReadonlyDoesNotOfferMenuOrPicker) {
    auto field = _new<MenuEditor<ATextField>>();
    field->setText("readonly");
    field->setEditable(false);
    auto connection = AImeConnection::create(field);
    auto state = _new<PickerState>();
    connection->setServer(std::make_unique<ControlledPicker>(state));
    EXPECT_FALSE(connection->supportsEmojiPicker());
    EXPECT_FALSE(emojiAction(field->menu()));
    EXPECT_FALSE(connection->showEmojiPicker());
    pressSemicolon(field);
    EXPECT_EQ(state->shown, 0u);
    EXPECT_FALSE(connection->commit("🙂"));
    EXPECT_EQ(field->getText(), "readonly");
}

TEST_F(UIEmojiPickerField, RetainedMenuActionDoesNotKeepDestroyedEditorAlive) {
    _<MenuEditor<ATextField>> field = _new<MenuEditor<ATextField>>();
    auto connection = AImeConnection::create(field);
    auto state = _new<PickerState>();
    connection->setServer(std::make_unique<ControlledPicker>(state));
    auto action = emojiAction(field->menu());
    ASSERT_TRUE(action);
    _weak<MenuEditor<ATextField>> weakField = field;
    field = nullptr;
    EXPECT_TRUE(weakField.expired());
    action->onAction();
    uitest::frame();
    EXPECT_EQ(state->shown, 0u);
    EXPECT_FALSE(connection->showEmojiPicker());
    EXPECT_FALSE(connection->commit("🙂"));
}

TEST_F(UIEmojiPickerField, EditablePasswordAllowsPickerWithoutExposingSurroundingText) {
    auto field = _new<MenuEditor<ATextField>>();
    field->setText("secret");
    field->setPasswordMode(true);
    auto connection = AImeConnection::create(field);
    auto state = _new<PickerState>();
    connection->setServer(std::make_unique<ControlledPicker>(state));
    EXPECT_TRUE(emojiAction(field->menu()));
    EXPECT_TRUE(connection->showEmojiPicker());
    EXPECT_FALSE(connection->surrounding());
    EXPECT_EQ(field->getText(), "secret");
}

class EmojiValidatedField : public MenuEditor<ATextField> {
    bool isValidText(std::u32string_view text) override { return text.find(U'🙂') == std::u32string_view::npos; }
};

TEST_F(UIEmojiPickerField, ValidationRejectsEmojiWithoutChangingTextOrSelection) {
    auto field = _new<EmojiValidatedField>();
    field->setText("ab中cd");
    field->setSelection({ 2, 3 });
    auto connection = AImeConnection::create(field);
    connection->setServer(std::make_unique<ControlledPicker>(_new<PickerState>()));
    ASSERT_TRUE(connection->showEmojiPicker());
    EXPECT_FALSE(connection->commit("🙂"));
    EXPECT_EQ(field->getText(), "ab中cd");
    EXPECT_EQ(field->selection(), (ACursorSelectable::Selection { 2, 3 }));
}

} // namespace
