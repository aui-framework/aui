/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <AUI/UITest.h>
#include <AUI/Platform/AImeConnection.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/ATextField.h>
#include <AUI/View/ATextArea.h>
#include <AUI/View/AScrollArea.h>
#include <functional>
#include <stdexcept>

using namespace declarative;
using namespace ass;

namespace {
enum class EditorKind { FIELD, AREA };

struct NativeState {
    AString commitOnFocusOut;
    bool commitDuringCancel = false;
    unsigned cancelCount = 0;
    unsigned focusOutCount = 0;
    AOptional<ARect<int>> lastCaret;
    std::function<void()> onCancel;
};

class ControlledIme final : public AImeConnection::IServer {
public:
    ControlledIme(const _<AImeConnection>& connection, _<NativeState> state)
        : mConnection(connection), mState(std::move(state)) {}

    void cancel() override {
        ++mState->cancelCount;
        if (mState->onCancel) {
            mState->onCancel();
        }
        if (mState->commitDuringCancel) {
            if (auto connection = mConnection.lock()) {
                connection->commit("must not be inserted");
            }
        }
    }
    void focusOut() override {
        ++mState->focusOutCount;
        if (!mState->commitOnFocusOut.empty()) {
            if (auto connection = mConnection.lock()) {
                connection->commit(mState->commitOnFocusOut);
            }
        }
    }
    void updateCaret(ARect<int> rect) override {
        mState->lastCaret = rect;
    }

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
        mConnection = AImeConnection::create(_<AImeConnection::IClient>(mView, mEditor));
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

TEST_P(UIIme, NativeResetExceptionDoesNotBlockSubsequentInput) {
    auto state = _new<NativeState>();
    mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
    state->onCancel = [] { throw std::runtime_error("native reset failed"); };
    EXPECT_THROW(mConnection->cancel(), std::runtime_error);
    state->onCancel = {};
    ASSERT_TRUE(mConnection->commit("ok"));
    EXPECT_EQ(mEditor->getText(), "abokcd");
}

TEST_P(UIIme, ReentrantFinishDuringResetClosesOnce) {
    auto state = _new<NativeState>();
    mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
    state->onCancel = [this] { mConnection->finish(); };
    mConnection->cancel();
    EXPECT_FALSE(mConnection->active());
    EXPECT_EQ(state->cancelCount, 1u);
    EXPECT_EQ(state->focusOutCount, 1u);
    EXPECT_FALSE(mConnection->commit("late"));
}

TEST_P(UIIme, ReportsEachPreeditCaretBeforeTheNextFrame) {
    mEditor->setText("");
    mEditor->setSelection(0);
    uitest::frame();
    auto state = _new<NativeState>();
    mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
    AObject::connect(mWindow->layoutUpdateComplete, mWindow.get(), [connection = mConnection] {
        connection->updateCaret();
    });
    for (std::u32string text : { U"n", U"ni", U"ni h", U"ni ha", U"ni hao",
                                U"年", U"你", U"你和", U"你哈", U"你好" }) {
        SCOPED_TRACE(text.size());
        mWindow->requestLayout();
        mConnection->preedit({ .text = text, .cursor = text.size() });
        ASSERT_TRUE(state->lastCaret);
        const auto immediate = *state->lastCaret;
        uitest::frame();
        EXPECT_EQ(immediate, mEditor->imeCaretRect());
        EXPECT_EQ(mEditor->getText(), "");
    }
}

TEST_P(UIIme, ReportsEachCommittedCaretBeforeTheNextFrame) {
    mEditor->setText("");
    mEditor->setSelection(0);
    uitest::frame();
    auto state = _new<NativeState>();
    mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
    for (const auto* text : { "你", "好", " hello world" }) {
        SCOPED_TRACE(text);
        ASSERT_TRUE(mConnection->commit(text));
        ASSERT_TRUE(state->lastCaret);
        const auto immediate = *state->lastCaret;
        uitest::frame();
        EXPECT_EQ(immediate, mEditor->imeCaretRect());
    }
}

TEST_P(UIIme, CaretQueryDoesNotApplyPendingLayout) {
    uitest::frame();
    unsigned layouts = 0;
    AObject::connect(mWindow->layoutUpdateComplete, mWindow.get(), [&] { ++layouts; });
    mWindow->requestLayout();

    const auto previous = mEditor->imeCaretRect();
    EXPECT_TRUE(mWindow->hasPendingLayout());
    EXPECT_EQ(layouts, 0u);

    mEditor->imePrepareCaret();
    EXPECT_FALSE(mWindow->hasPendingLayout());
    EXPECT_EQ(layouts, 1u);
    EXPECT_EQ(mEditor->imeCaretRect(), previous);
}

TEST_P(UIIme, ConnectingDuringParentLayoutDefersCaretUntilGeometryIsStable) {
    auto state = _new<NativeState>();
    bool connected = false;
    AAbstractSignal::AutoDestroyedConnection onGeometryChanged {
        AObject::connect(mView->geometryChanged, mWindow, [&] {
            mConnection->setServer(std::make_unique<ControlledIme>(mConnection, state));
            EXPECT_FALSE(state->lastCaret);
            connected = true;
        }),
    };
    mView->setCustomStyle({ FixedSize { 300_px, 100_px } });
    mWindow->requestLayout();
    mWindow->applyPendingLayout();
    ASSERT_TRUE(connected);
    mConnection->updateCaret();
    ASSERT_TRUE(state->lastCaret);
    EXPECT_EQ(*state->lastCaret, mEditor->imeCaretRect());
}

TEST_P(UIIme, InitialNativeCaretMatchesFirstPaint) {
    auto view = GetParam() == EditorKind::FIELD ? _<AView>(_new<ATextField>()) : _<AView>(_new<ATextArea>());
    auto& editor = dynamic_cast<AAbstractTypeable&>(*view);
    view->setCustomStyle({ FixedSize { 100_px, 120_px }, Padding { 8_px }, FontSize { 20_px } });
    mWindow->setContents(Vertical { view });
    editor.setText("first second third");
    editor.setSelection(editor.getText().length());
    if (auto area = _cast<ATextArea>(view)) {
        area->setVerticalAlign(VerticalAlign::MIDDLE);
    }
    mWindow->setFocusedView(view);
    auto connection = AImeConnection::create(_<AImeConnection::IClient>(view, &editor));
    auto state = _new<NativeState>();
    connection->setServer(std::make_unique<ControlledIme>(connection, state));

    ASSERT_TRUE(state->lastCaret);
    const auto immediate = *state->lastCaret;
    EXPECT_FALSE(mWindow->hasPendingLayout());
    EXPECT_GE(immediate.p1.x, view->getPositionInWindow().x);
    EXPECT_LT(immediate.p1.x, view->getPositionInWindow().x + view->getWidth());
    uitest::frame();
    EXPECT_EQ(immediate, editor.imeCaretRect());
    connection->finish();
}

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

TEST_P(UIIme, ExplicitReplacementIsIndependentOfTheSelection) {
    mEditor->setSelection(6);
    ASSERT_TRUE(mConnection->commit("B", AImeConnection::Selection { 1, 2 }));
    EXPECT_EQ(mEditor->getText(), "aB中🙂cd");
    EXPECT_EQ(mEditor->selection(), (AImeConnection::Selection { 2, 2 }));
    EXPECT_EQ(mChanging, 1u);
}

TEST_P(UIIme, EmptyExplicitReplacementDeletesOnlyTheRequestedRange) {
    ASSERT_TRUE(mConnection->commit("", AImeConnection::Selection { 3, 5 }));
    EXPECT_EQ(mEditor->getText(), "ab中d");
    EXPECT_EQ(mEditor->selection(), (AImeConnection::Selection { 3, 3 }));
    EXPECT_EQ(mChanging, 1u);
}

TEST_P(UIIme, ExplicitReplacementIsAtomicOnCancelAndRejection) {
    const AImeConnection::Selection range { 1, 2 };
    mEditor->setMaxTextLength(6);
    mConnection->preedit({ U"preview", 7, {} }, range);
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mConnection->surrounding()->replacement, range);
    mConnection->cancel();
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mEditor->selection(), (AImeConnection::Selection { 2, 4 }));
    EXPECT_FALSE(mConnection->commit("long", range));
    EXPECT_EQ(mEditor->getText(), "ab中🙂cd");
    EXPECT_EQ(mEditor->selection(), (AImeConnection::Selection { 2, 4 }));
    EXPECT_EQ(mChanging, 0u);
}

TEST_P(UIIme, ExplicitReplacementSurvivesPreeditUpdates) {
    mConnection->preedit({ U"first", 5, {} }, AImeConnection::Selection { 3, 5 });
    mConnection->preedit({ U"second", 6, {} });
    mConnection->preedit({});
    ASSERT_TRUE(mConnection->commit("文"));
    EXPECT_EQ(mEditor->getText(), "ab中文d");
    EXPECT_EQ(mChanging, 1u);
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

TEST_P(UIIme, EscapeCancelsActivePreeditWithoutLeavingEditor) {
    preedit();
    mView->onKeyDown(AInput::ESCAPE);
    EXPECT_FALSE(mEditor->isComposing());
    EXPECT_EQ(mWindow->getFocusedView(), mView);
}

TEST_P(UIIme, EscapeLeavesEditorAfterCompositionEnds) {
    preedit();
    ASSERT_TRUE(mConnection->commit("你好"));
    // WM_IME_ENDCOMPOSITION follows the result even when the IME has already committed it.
    mConnection->preedit({});
    mView->onKeyDown(AInput::ESCAPE);
    EXPECT_FALSE(mWindow->getFocusedView());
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
    auto connection = AImeConnection::create(field);
    connection->preedit({ U"bad!", 4, {} });
    EXPECT_FALSE(connection->commit("bad!"));
    EXPECT_EQ(field->getText(), "abcd");
    EXPECT_EQ(field->selection(), (ACursorSelectable::Selection { 1, 3 }));
}

TEST_F(UIImeField, PasswordDoesNotExposeSurroundingTextAndReadonlyRejectsCommit) {
    auto field = _new<ATextField>();
    field->setText("secret");
    field->setPasswordMode(true);
    auto connection = AImeConnection::create(field);
    EXPECT_FALSE(connection->surrounding());
    field->setEditable(false);
    EXPECT_FALSE(connection->commit("replacement"));
    EXPECT_EQ(field->getText(), "secret");
}

class UIImeArea : public testing::UITest {};

TEST_F(UIImeArea, CrLfCountsAsOneLineBreakForLengthLimitAndCursor) {
    auto area = _new<ATextArea>();
    area->setMaxTextLength(3);
    auto connection = AImeConnection::create(area);
    ASSERT_TRUE(connection->commit("a\r\nb"));
    EXPECT_EQ(area->getText(), "a\nb");
    EXPECT_EQ(connection->surrounding()->cursor, 3u);
    area->setMaxTextLength(4);
    ASSERT_TRUE(connection->commit("X"));
    EXPECT_EQ(area->getText(), "a\nbX");
}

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
    auto connection = AImeConnection::create(area);
    auto state = _new<NativeState>();
    connection->setServer(std::make_unique<ControlledIme>(connection, state));
    AString committed;
    for (int row = 0; row < 25; ++row) {
        committed += "row\n";
    }
    const AString voiceText = "你好 hello world from the native input method";
    for (float scale : { 1.f, 1.5f }) {
        SCOPED_TRACE(scale);
        viewport->setCustomStyle({ FixedSize { 160_dp, 120_dp } });
        window->setScalingParams({ .scalingFactor = scale });
        area->setText(committed);
        area->setSelection(0);
        area->setSelection(committed.length());
        uitest::frame();
        connection->preedit({ U"nihao", 5, {} });
        ASSERT_TRUE(state->lastCaret);
        const auto preeditCaret = *state->lastCaret;
        uitest::frame();
        EXPECT_EQ(preeditCaret, area->imeCaretRect());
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
        ASSERT_TRUE(connection->commit(voiceText));
        ASSERT_TRUE(state->lastCaret);
        const auto committedCaret = *state->lastCaret;
        uitest::frame();
        EXPECT_EQ(committedCaret, area->imeCaretRect());
        EXPECT_EQ(area->getText(), committed + voiceText);
        connection->cancel();
        uitest::frame();
    }
}

TEST_F(UIImeArea, CompositionKeepsCommittedTextWrapped) {
    // regression: composing rebuilt the text area split only at spaces, so committed CJK became one word that stopped
    // wrapping while composing and wrapped again on commit
    auto area = _new<ATextArea>();
    area->setCustomStyle({ FixedSize { 200_px, 120_px }, FontSize { 20_px } });
    auto window = _new<AWindow>();
    window->setContents(Vertical {
        area,
    });
    window->setSize({ 500, 300 });
    window->show();
    uitest::frame();
    area->focus();
    uitest::frame();
    auto connection = AImeConnection::create(area);
    const auto firstLine = area->imeCaretRect();
    for (int i = 0; i < 7; ++i) {
        ASSERT_TRUE(connection->commit("你好"));
    }
    uitest::frame();
    const auto committed = area->imeCaretRect();
    ASSERT_GT(committed.p1.y, firstLine.p1.y) << "the committed text must wrap for this test";

    for (std::u32string preedit : { U"n", U"ni", U"ni hao", U"你好" }) {
        SCOPED_TRACE(preedit.size());
        connection->preedit({ preedit, preedit.size(), {} });
        uitest::frame();
        const auto caret = area->imeCaretRect();
        EXPECT_GE(caret.p1.y, committed.p1.y);
        EXPECT_LT(caret.p1.x, area->getPositionInWindow().x + area->getWidth());
    }
    connection->cancel();
    uitest::frame();
    EXPECT_EQ(area->imeCaretRect(), committed);
    connection->finish();
}

}   // namespace
