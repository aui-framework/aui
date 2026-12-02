/*
 * SPDX-License-Identifier: MPL-2.0
 */
#include <AUI/UITest.h>
#include <AUI/Platform/AImeConnection.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/ATextField.h>
#include <AUI/View/ATextArea.h>
#include <AUI/View/AScrollArea.h>

using namespace declarative;
using namespace ass;

namespace {
enum class EditorKind { FIELD, AREA };

struct NativeState {
    AString commitOnFocusOut;
    bool commitDuringCancel = false;
};

class ControlledIme final : public AImeConnection::IServer {
public:
    ControlledIme(const _<AImeConnection>& connection, _<NativeState> state)
        : mConnection(connection), mState(std::move(state)) {}

    void cancel() override {
        if (mState->commitDuringCancel) {
            if (auto connection = mConnection.lock()) {
                connection->commit("must not be inserted");
            }
        }
    }
    void focusOut() override {
        if (!mState->commitOnFocusOut.empty()) {
            if (auto connection = mConnection.lock()) {
                connection->commit(mState->commitOnFocusOut);
            }
        }
    }
    void updateCaret(ARect<int>) override {}

private:
    _weak<AImeConnection> mConnection;
    _<NativeState> mState;
};

class UIIme : public testing::UITest, public testing::WithParamInterface<EditorKind> {
protected:
    void SetUp() override {
        UITest::SetUp();
        mView = GetParam() == EditorKind::FIELD ? _<AView>(_new<ATextField>()) : _<AView>(_new<ATextArea>());
        mEditor = dynamic_cast<AAbstractTypeable*>(mView.get());
        mView->setCustomStyle({ FixedSize { 400_px, 120_px }, Padding { 8_px }, FontSize { 20_px } });
        mWindow = _new<AWindow>();
        mWindow->setContents(Vertical {
            mView,
        });
        mWindow->setSize({ 500, 300 });
        mWindow->show();
        uitest::frame();
        mView->focus();
        uitest::frame();
        mEditor->setText("ab中🙂cd");
        mEditor->setSelection({ 2, 4 });
        AObject::connect(mEditor->textChanging, mView, [this](const AString&) { ++mChanging; });
        AObject::connect(mEditor->textChanged, mView, [this](const AString&) { ++mChanged; });
        mConnection = _new<AImeConnection>(mView);
    }

    void TearDown() override {
        mConnection->finish();
        mConnection = nullptr;
        UITest::TearDown();
    }

    void preedit() {
        mConnection->preedit({ U"nihao", 5, { { 0, 5, AImeConnection::Span::Style::UNDERLINE } } });
        uitest::frame();
    }

    _<AView> mView;
    AAbstractTypeable* mEditor = nullptr;
    _<AWindow> mWindow;
    _<AImeConnection> mConnection;
    unsigned mChanging = 0;
    unsigned mChanged = 0;
};

TEST_P(UIIme, PreeditDoesNotPublishOrReplaceCommittedText) {
    preedit();
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 2, 4 }));
    EXPECT_EQ(mChanging, 0);
    EXPECT_EQ(mChanged, 0);
    const auto surrounding = mConnection->surrounding();
    ASSERT_TRUE(surrounding);
    EXPECT_EQ(surrounding->text, "ab中🙂cd");
    EXPECT_EQ(surrounding->cursor, 2);
    EXPECT_EQ(surrounding->anchor, 4);
}

TEST_P(UIIme, CommitReplacesOriginalSelectionOnce) {
    preedit();
    ASSERT_TRUE(mConnection->commit("你好"));
    EXPECT_EQ(mEditor->getText(), "ab你好cd");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 4, 4 }));
    EXPECT_EQ(mChanging, 1);
    EXPECT_EQ(mChanged, 0);
}

TEST_P(UIIme, PreeditEndDoesNotLosePendingReplacement) {
    preedit();
    mConnection->preedit({});
    uitest::frame();
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    ASSERT_TRUE(mConnection->commit("你好"));
    EXPECT_EQ(mEditor->getText(), "ab你好cd");
    EXPECT_EQ(mChanging, 1);
}

TEST_P(UIIme, CancelRestoresOriginalSelectionWithoutPublishingText) {
    mEditor->setSelection({ 4, 2 });
    preedit();
    mConnection->cancel();
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    const auto surrounding = mConnection->surrounding();
    ASSERT_TRUE(surrounding);
    EXPECT_EQ(surrounding->cursor, 4);
    EXPECT_EQ(surrounding->anchor, 2);
    EXPECT_EQ(mChanging, 0);
    EXPECT_EQ(mChanged, 0);
}

TEST_P(UIIme, CancelDiscardsTextReturnedByNativeReset) {
    auto state = _new<NativeState>();
    state->commitDuringCancel = true;
    mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
    preedit();
    mConnection->cancel();
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 2, 4 }));
    EXPECT_EQ(mChanging, 0);
}

TEST_P(UIIme, FocusSwitchCancelsUnconfirmedTextAndRejectsLateCommit) {
    preedit();
    auto other = _new<ATextField>();
    other->setText("other field");
    mWindow->addView(other);
    other->focus();
    uitest::frame();
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_FALSE(mConnection->commit("late text"));
    EXPECT_EQ(other->getText(), "other field");
    EXPECT_EQ(mChanging, 0);
}

TEST_P(UIIme, NativeShutdownCommitBelongsToOldField) {
    auto state = _new<NativeState>();
    state->commitOnFocusOut = "你好";
    mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
    preedit();
    auto other = _new<ATextField>();
    other->setText("other field");
    mWindow->addView(other);
    other->focus();
    uitest::frame();
    EXPECT_EQ(mEditor->getText(), "ab你好cd");
    EXPECT_EQ(other->getText(), "other field");
    EXPECT_EQ(mChanging, 1);
    EXPECT_EQ(mChanged, 1);
    EXPECT_FALSE(mConnection->commit("late text"));
}

TEST_P(UIIme, OverLimitCommitDoesNotPartiallyEraseSelection) {
    mEditor->setText("abcd");
    mEditor->setSelection({ 1, 3 });
    mEditor->setMaxTextLength(4);
    const auto changedBefore = mChanged;
    preedit();
    ASSERT_FALSE(mConnection->commit("你好🙂"));
    EXPECT_EQ(mEditor->getText(), "abcd");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 1, 3 }));
    EXPECT_EQ(mChanging, 0);
    EXPECT_EQ(mChanged, changedBefore);
}

TEST_P(UIIme, ExactLengthLimitAcceptsCompleteUnicodeReplacement) {
    mEditor->setText("abcd");
    mEditor->setSelection({ 1, 3 });
    mEditor->setMaxTextLength(4);
    preedit();
    ASSERT_TRUE(mConnection->commit("你好"));
    EXPECT_EQ(mEditor->getText(), "a你好d");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 3, 3 }));
    EXPECT_EQ(mChanging, 1);
}

TEST_P(UIIme, SurroundingDeletionUsesCodepointsAndPreservesCursor) {
    mEditor->setText("é中🙂X");
    mEditor->setSelection(3);
    ASSERT_TRUE(mConnection->deleteSurrounding(-2, 2));
    EXPECT_EQ(mEditor->getText(), "éX");
    EXPECT_EQ(mEditor->selection(), (ACursorSelectable::Selection { 1, 1 }));
    EXPECT_EQ(mChanging, 1);
}

TEST_P(UIIme, ProgrammaticReplacementCancelsOldComposition) {
    preedit();
    mEditor->setText("new text");
    mEditor->setSelection(8);
    ASSERT_TRUE(mConnection->commit("!"));
    EXPECT_EQ(mEditor->getText(), "new text!");
}

TEST_P(UIIme, PreeditCaretMatchesEquivalentTextThroughWrappingScrollingAndDpi) {
    auto reference = GetParam() == EditorKind::FIELD ? _<AView>(_new<ATextField>()) : _<AView>(_new<ATextArea>());
    for (const auto& view : { mView, reference }) {
        view->setCustomStyle({
            FixedSize { 100_dp, 120_dp },
            Padding { 8_dp },
            FontSize { 20_dp },
            LineHeight { 1.5f },
        });
    }
    mWindow->addView(reference);
    uitest::frame();
    auto& referenceEditor = dynamic_cast<AAbstractTypeable&>(*reference);
    referenceEditor.setText("abfirst second thirdcd");
    referenceEditor.setSelection(0);
    referenceEditor.setSelection(20);
    mConnection->preedit({ U"first second third", 18, {} });
    for (float scale : { 1.f, 1.5f }) {
        mWindow->setScalingParams({ .scalingFactor = scale });
        uitest::frame();
        const auto actual = mEditor->imeCaretRect();
        const auto expected = referenceEditor.imeCaretRect();
        EXPECT_EQ(actual.p1 - mView->getPositionInWindow(), expected.p1 - reference->getPositionInWindow());
        EXPECT_EQ(actual.size(), expected.size());
        EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    }
}

INSTANTIATE_TEST_SUITE_P(TextEditors, UIIme, testing::Values(EditorKind::FIELD, EditorKind::AREA));

class UIImeField : public testing::UITest {};

class ValidatedField : public ATextField {
    bool isValidText(std::u32string_view text) override { return text.find(U'!') == std::u32string_view::npos; }
};

TEST_F(UIImeField, ValidationRejectsWholeCompositionWithoutErasingSelection) {
    auto field = _new<ValidatedField>();
    field->setText("abcd");
    field->setSelection({ 1, 3 });
    auto connection = _new<AImeConnection>(field);
    connection->preedit({ U"bad!", 4, {} });
    EXPECT_FALSE(connection->commit("bad!"));
    EXPECT_EQ(field->getText(), "abcd");
    EXPECT_EQ(field->selection(), (ACursorSelectable::Selection { 1, 3 }));
}

TEST_F(UIImeField, PasswordDoesNotExposeSurroundingTextAndReadonlyRejectsCommit) {
    auto field = _new<ATextField>();
    field->setText("secret");
    field->setPasswordMode(true);
    auto connection = _new<AImeConnection>(field);
    EXPECT_FALSE(connection->surrounding());
    field->setEditable(false);
    EXPECT_FALSE(connection->commit("replacement"));
    EXPECT_EQ(field->getText(), "secret");
}

class UIImeArea : public testing::UITest {};

TEST_F(UIImeArea, CaretStaysVisibleInScrollAreaDuringPreeditAndResize) {
    auto area = _new<ATextArea>();
    area->setCustomStyle({ FontSize { 20_dp }, LineHeight { 1.5f } });
    auto viewport = AScrollArea::Builder().withContents(area).build();
    viewport->setCustomStyle({ FixedSize { 160_dp, 120_dp } });
    auto window = _new<AWindow>();
    window->setContents(Vertical {
        viewport,
    });
    window->setSize({ 500, 300 });
    window->show();
    uitest::frame();
    area->focus();
    uitest::frame();
    auto connection = _new<AImeConnection>(area);
    AString committed;
    for (int row = 0; row < 25; ++row) {
        committed += "row\n";
    }
    for (float scale : { 1.f, 1.5f }) {
        SCOPED_TRACE(scale);
        viewport->setCustomStyle({ FixedSize { 160_dp, 120_dp } });
        window->setScalingParams({ .scalingFactor = scale });
        area->setText(committed);
        area->setSelection(0);
        area->setSelection(committed.length());
        uitest::frame();
        connection->preedit({ U"nihao", 5, {} });
        uitest::frame();
        for (bool compact : { false, true }) {
            SCOPED_TRACE(compact);
            if (compact) {
                viewport->setCustomStyle({ FixedSize { 120_dp, 60_dp } });
                uitest::frame();
            }
            ASSERT_GT(viewport->scroll().y, 0u);
            const auto caret = area->imeCaretRect().p1;
            const auto origin = viewport->getPositionInWindow();
            EXPECT_GE(caret.x, origin.x);
            EXPECT_LT(caret.x, origin.x + viewport->getWidth());
            EXPECT_GE(caret.y, origin.y);
            EXPECT_LT(caret.y, origin.y + viewport->getHeight());
            EXPECT_EQ(area->getText(), committed);
        }
        connection->cancel();
        uitest::frame();
    }
}

}   // namespace
