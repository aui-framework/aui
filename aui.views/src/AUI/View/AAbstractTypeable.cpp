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

//
// Created by alex2 on 5/23/2021.
//


#include <AUI/Platform/AClipboard.h>
#include "AAbstractTypeable.h"


#include "AUI/Platform/APlatform.h"
#include "AUI/Render/IRenderer.h"
#include "AUI/Render/RenderHints.h"
#include "AUI/Util/ARaiiHelper.h"
#include <AUI/Util/AMetric.h>
#include <AUI/Action/AMenu.h>
#include <AUI/Util/kAUI.h>
#include <AUI/i18n/AI18n.h>
#include <AUI/Platform/ASurface.h>
#include <AUI/Thread/AThread.h>
#include <AUI/View/AView.h>

_<ATimer> AAbstractTypeable::blinkTimer()
{
    using namespace std::chrono_literals;
    static _weak<ATimer> t;
    if (auto l = t.lock()) {
        return l;
    }
    auto timer = _new<ATimer>(500ms);
    timer->start();
    t = timer;
    return timer;
}

void AAbstractTypeable::updateCursorBlinking()
{
    mBlinkTimer->restart();
    mCursorBlinkVisible = true;
    mCursorBlinkCount = 0;
    cursorSelectableRedraw();
}

AAbstractTypeable::AAbstractTypeable()
{

}

AAbstractTypeable::~AAbstractTypeable()
{
}

void AAbstractTypeable::handleKey(AInput::Key key)
{
    if (AInput::isKeyDown(AInput::LBUTTON))
        return;
    if (key == AInput::BACKSPACE || key == AInput::DEL || key == AInput::HOME || key == AInput::END) {
        cancelImeComposition();
    }
    if (AImeConnection::isEmojiPickerShortcut(key, AImeConnection::Modifiers::held())) {
        if (auto connection = imeConnection(); connection && connection->supportsEmojiPicker()) {
            connection->showEmojiPicker();
            return;
        }
    }

    mTextChangedFlag = true;
    switch (key)
    {
        case AInput::BACKSPACE:
            if (hasSelection()) {
                eraseSelection();
            } else {
                if (mCursorIndex != 0) {
                    typeableErase(mCursorIndex - 1, mCursorIndex);
                    mCursorIndex -= 1;
                    typeableInvalidateFont();
                }
            }
            break;
        case AInput::DEL:
            if (hasSelection()) {
                eraseSelection();
            } else {
                if (AInput::isKeyDown(AInput::LCONTROL) || AInput::isKeyDown(AInput::RCONTROL)) {
                    auto index = typeableFind(' ', mCursorIndex);
                    if (index == AString::NPOS) {
                        index = length();
                    } else {
                        index = index + 1;
                    }

                    typeableErase(mCursorIndex, index);
                    typeableInvalidateFont();
                } else {
                    if (mCursorIndex < length())
                    {
                        typeableErase(mCursorIndex, mCursorIndex + 1);
                        typeableInvalidateFont();
                    }
                }
            }
            break;

        case AInput::LEFT:
            moveCursorLeft();
            return;

        case AInput::RIGHT:
            moveCursorRight();
            return;

        case AInput::UP:
            moveCursorUp();
            return;

        case AInput::DOWN:
            moveCursorDown();
            return;

        case AInput::HOME:
            fastenSelection();
            mCursorIndex = 0;
            break;
        case AInput::END:
            fastenSelection();
            mCursorIndex = length();
            break;

        default:
            if (AInput::isKeyDown(AInput::CMD_CTRL) || AInput::isKeyDown(AInput::RCMD_CTRL)) {
                switch (key) {
                    case AInput::A: // select all
                        selectAll();
                        break;

                    case AInput::C: // copy
                        copyToClipboard();
                        break;

                    case AInput::X: // cut
                        cutToClipboard();
                        break;

                    case AInput::V: // paste
                        pasteFromClipboard();
                        break;

                    default:
                        return;
                }
            } else {
                return;
            }
    }

    if (textChanging) {
        emitTextChanging(getText());
    }

    onCursorIndexChanged();
    updateCursorBlinking();

    cursorSelectableRedraw();
}

void AAbstractTypeable::fastenSelection() {
    if (!AInput::isKeyDown(AInput::LSHIFT) && !AInput::isKeyDown(AInput::RSHIFT)) {
        mCursorSelection.reset();
    } else if (!mCursorSelection) {
        mCursorSelection = mCursorIndex;
    }
}

void AAbstractTypeable::eraseSelection() {
    AUI_ASSERT(hasSelection());

    auto sel = selection();
    typeableErase(sel.begin, sel.end);
    typeableInvalidateFont();
    mCursorSelection.reset();
    mCursorIndex = sel.begin;
}

void AAbstractTypeable::paste(AString content) {
    cancelImeComposition();
    // The cursor may sit past the end if the text was replaced from the outside; typeableInsert
    // would then throw out_of_range.
    mCursorIndex = std::min(mCursorIndex, static_cast<unsigned>(length()));
    auto pastePos = mCursorIndex;
    AOptional<AString> prevContents;
    if (mCursorSelection) {
        prevContents = getText();
        auto sel = selection();
        pastePos = sel.begin;
        typeableErase(sel.begin, sel.end);
    }
    if (mMaxTextLength <= length())
        return;

    if (!mIsMultiline) {
        content = content.replacedAll("\n", "");
    }
    if (typeableInsert(pastePos, content)) {
        // AString holds UTF-8 bytes while the contents are code points, so the cursor must advance
        // by the number of characters inserted, not by the byte count.
        mCursorIndex = pastePos + content.utf8().length();
        mCursorSelection.reset();

        typeableInvalidateFont();
        onCursorIndexChanged();
    } else if (prevContents) {
        setText(*prevContents);
    }
}

void AAbstractTypeable::pasteFromClipboard() {
    paste(AClipboard::pasteFromClipboard());
}

void AAbstractTypeable::cutToClipboard() {
    cancelImeComposition();
    if (!mIsCopyable)
        return;

    auto sel = selection();
    AClipboard::copyToClipboard(selectedText());
    typeableErase(sel.begin, sel.end);
    mCursorIndex = sel.begin;
    mCursorSelection.reset();
    typeableInvalidateFont();
    onCursorIndexChanged();
}

void AAbstractTypeable::copyToClipboard() const {
    if (!mIsCopyable)
        return;

    AClipboard::copyToClipboard(selectedText());
}

void AAbstractTypeable::enterChar(AChar c)
{
    cancelImeComposition();
    if (AInput::isKeyDown(AInput::LBUTTON) ||
        AInput::isKeyDown(AInput::LCONTROL) ||
        AInput::isKeyDown(AInput::RCONTROL))
        return;
    if (c == '\r') {
        c = '\n';
    }
    // Platforms also report some keys as control characters (WM_CHAR sends Escape as 0x1B, Backspace as 0x08,
    // Ctrl+Backspace as 0x7F); those keys are handled as key events, and only a line break is text.
    if (c.isAsciiControl() && c != '\n') {
        return;
    }

    mTextChangedFlag = true;
    auto cursorIndexCopy = mCursorIndex;

    if (hasSelection()) {
        auto sel = selection();
        typeableErase(sel.begin, sel.end);

        switch (c)
        {
            default:
                if (typeableInsert(sel.begin, c)) {
                    mCursorIndex = sel.begin + 1;
                } else {
                    mCursorIndex = sel.begin;
                }
        }
        mCursorSelection.reset();
    } else {
        if (mMaxTextLength <= length())
            return;
        if (!typeableInsert(mCursorIndex, c)) {
            return;
        }
        ++mCursorIndex;
    }
    typeableInvalidateFont();
    updateCursorBlinking();
    onCursorIndexChanged();

    if (!AInput::isKeyDown(AInput::LSHIFT) && !AInput::isKeyDown(AInput::RSHIFT))
    {
        mCursorSelection.reset();
    }

    cursorSelectableRedraw();
}

AMenuModel AAbstractTypeable::composeContextMenuImpl() {
    AMenuModel menu {
        {
            .name = "aui.cut"_i18n,
            .shortcut = AInput::CMD_CTRL + AInput::X,
            .onAction = [this] { cutToClipboard(); },
            .enabled = hasSelection(),
        },
        {
            .name = "aui.copy"_i18n,
            .shortcut = AInput::CMD_CTRL + AInput::C,
            .onAction = [this] { copyToClipboard(); },
            .enabled = hasSelection(),
        },
        {
            .name = "aui.paste"_i18n,
            .shortcut = AInput::CMD_CTRL + AInput::V,
            .onAction = [this] { pasteFromClipboard(); },
            .enabled = !AClipboard::isEmpty(),
        },
        { .type = AMenu::SEPARATOR },
        {
            .name = "aui.select_all"_i18n,
            .shortcut = AInput::CMD_CTRL + AInput::A,
            .onAction = [this] { selectAll(); },
            .enabled = !getText().empty(),
        },
    };
    if (auto connection = imeConnection(); connection && connection->supportsEmojiPicker()) {
        auto view = dynamic_cast<AView*>(this);
        menu.push_back({ .type = AMenu::SEPARATOR });
        menu.push_back({
            .name = "aui.select_emoji"_i18n,
            .shortcut = AImeConnection::emojiPickerShortcut(),
            .onAction = [weakView = _weak<AView>(aui::ptr::shared_from_this(view))] {
                // Native and fallback menus may own focus. Restore the original editor, not the currently focused one.
                AMenu::close();
                if (auto view = weakView.lock()) {
                    view->focus();
                    AThread::main()->enqueue([weakView] {
                        auto view = weakView.lock();
                        if (!view || !view->getWindow() || view->getWindow()->getFocusedView() != view) {
                            return;
                        }
                        auto editor = dynamic_cast<AAbstractTypeable*>(view.get());
                        if (auto connection = editor->imeConnection()) {
                            connection->showEmojiPicker();
                        }
                    });
                }
            },
        });
    }
    return menu;
}

void AAbstractTypeable::setText(const AString& t)
{
    updateSelectionOnTextSet(t);
    updateCursorBlinking();
    onCursorIndexChanged();

    typeableInvalidateFont();
    emitTextChanged(t);
}

void AAbstractTypeable::updateSelectionOnTextSet(const AString& t) {
    mCursorIndex = length();
    mCursorSelection = 0;
}

void AAbstractTypeable::drawCursorImpl(IRenderer& renderer, glm::ivec2 position, unsigned int lineHeight) {
    if (!isCursorBlinkVisible()) {
        return;
    }
    renderer.setBlending(Blending::INVERSE_DST);
    AUI_DEFER { renderer.setBlending(Blending::NORMAL); };
    renderer.rectangle(ASolidBrush{}, position, {1, lineHeight});
}

void AAbstractTypeable::moveCursorLeft() {
    cancelImeComposition();
    fastenSelection();
    if (mCursorIndex) {
        if (AInput::isKeyDown(AInput::LCONTROL) || AInput::isKeyDown(AInput::RCONTROL)) {
            if (mCursorIndex <= 1) {
                mCursorIndex = 0;
            } else {
                mCursorIndex = typeableReverseFind(' ', mCursorIndex - 2) + 1;
            }
        } else {
            mCursorIndex -= 1;
        }
    }
    onCursorIndexChanged();
    updateCursorBlinking();
    cursorSelectableRedraw();
}

void AAbstractTypeable::moveCursorRight() {
    cancelImeComposition();
    fastenSelection();
    if (mCursorIndex < length()) {
        if (AInput::isKeyDown(AInput::LCONTROL) || AInput::isKeyDown(AInput::RCONTROL)) {
            auto index = typeableFind(' ', mCursorIndex);
            if (index == AString::NPOS) {
                mCursorIndex = length();
            } else {
                mCursorIndex = index + 1;
            }
        } else {
            mCursorIndex += 1;
        }
    }
    onCursorIndexChanged();
    updateCursorBlinking();
    cursorSelectableRedraw();
}

void AAbstractTypeable::moveCursorUp() {
    cancelImeComposition();
    fastenSelection();
    if (mCursorIndex) {
        auto pos = getPosByIndex(mCursorIndex);

        mCursorIndex = cursorIndexByPos({pos.x, pos.y - dynamic_cast<IFontView*>(this)->getFontStyle().size});
    }
    onCursorIndexChanged();
    updateCursorBlinking();
    cursorSelectableRedraw();
}

void AAbstractTypeable::moveCursorDown() {
    cancelImeComposition();
    fastenSelection();
    if (mCursorIndex) {
        auto pos = getPosByIndex(mCursorIndex);
        mCursorIndex = cursorIndexByPos({pos.x, pos.y + dynamic_cast<IFontView*>(this)->getFontStyle().size});
    }
    onCursorIndexChanged();
    updateCursorBlinking();
    cursorSelectableRedraw();
}

void AAbstractTypeable::cancelImeComposition() {
    if (auto connection = imeConnection()) {
        connection->cancel();
    } else {
        imeCancel();
    }
}

void AAbstractTypeable::imePreedit(AImeConnection::Preedit preedit, AOptional<Selection> replacement) {
    if (!imeIsEditable()) {
        return;
    }
    const auto range = replacement.valueOr(imeReplacement());
    if (replacement && (range.begin > range.end || range.end > length())) {
        return;
    }
    mComposition.emplace(Composition { .preedit = std::move(preedit), .replacement = range });
    onImeCompositionChanged();
    updateCursorBlinking();
}

void AAbstractTypeable::imeCancel() {
    if (!mComposition) {
        return;
    }
    mComposition.reset();
    onImeCompositionChanged();
}

bool AAbstractTypeable::imeCommit(AString text, AOptional<Selection> replacement) {
    if (!imeIsEditable()) {
        return false;
    }
    const bool deleting = text.empty() && replacement && !replacement->empty();
    // Count the same characters that the editor stores. ATextArea discards CR when building its entries.
    text.erase(std::remove_if(text.begin(), text.end(), [this](char c) {
        return c == '\r' || (!mIsMultiline && c == '\n');
    }), text.end());
    if (text.empty() && !deleting) {
        imeCancel();
        return true;
    }
    const auto range = replacement.valueOr(imeReplacement());
    const auto count = text.utf8().length();
    const auto size = length();
    imeCancel();
    if (range.begin > range.end || range.end > size ||
        size - (range.end - range.begin) + count > mMaxTextLength) {
        return false;
    }
    if (!typeableReplace(range, text)) {
        return false;
    }
    mCursorIndex = range.begin + count;
    mCursorSelection.reset();
    mTextChangedFlag = true;
    typeableInvalidateFont();
    onCursorIndexChanged();
    updateCursorBlinking();
    cursorSelectableRedraw();
    emitTextChanging(getText());
    return true;
}

AOptional<AImeConnection::Surrounding> AAbstractTypeable::imeSurrounding() const {
    if (isPasswordField()) {
        return std::nullopt;
    }
    return AImeConnection::Surrounding {
        getText(), mCursorIndex, mCursorSelection.valueOr(mCursorIndex), imeReplacement(),
    };
}

bool AAbstractTypeable::imeDeleteSurrounding(int offset, unsigned count) {
    if (!imeIsEditable() || isPasswordField()) {
        return false;
    }
    const auto begin = int64_t(mCursorIndex) + offset;
    const auto end = begin + count;
    if (begin < 0 || end > int64_t(length())) {
        return false;
    }
    if (count == 0) {
        return true;
    }
    imeCancel();
    if (!typeableReplace({ unsigned(begin), unsigned(end) }, {})) {
        return false;
    }
    const auto adjust = [&](unsigned index) -> unsigned {
        if (index <= begin) {
            return index;
        }
        return index >= end ? index - count : unsigned(begin);
    };
    mCursorIndex = adjust(mCursorIndex);
    if (mCursorSelection) {
        mCursorSelection = adjust(*mCursorSelection);
    }
    mTextChangedFlag = true;
    typeableInvalidateFont();
    onCursorIndexChanged();
    updateCursorBlinking();
    cursorSelectableRedraw();
    emitTextChanging(getText());
    return true;
}

std::u32string AAbstractTypeable::imeDisplayText(std::u32string text) const {
    if (isComposing()) {
        const auto range = mComposition->replacement;
        text.replace(range.begin, range.end - range.begin, mComposition->preedit.text);
    }
    return text;
}

size_t AAbstractTypeable::imeDisplayIndex(size_t committedIndex) const {
    if (!isComposing()) {
        return committedIndex;
    }
    const auto range = mComposition->replacement;
    if (committedIndex <= range.begin) {
        return committedIndex;
    }
    if (committedIndex < range.end) {
        return range.begin;
    }
    return committedIndex - (range.end - range.begin) + mComposition->preedit.text.size();
}

size_t AAbstractTypeable::imeCursorIndex() const {
    if (!isComposing()) {
        return mCursorIndex;
    }
    return mComposition->replacement.begin + mComposition->preedit.cursor;
}

void AAbstractTypeable::drawImeUnderlines(
    IRenderer& renderer, const ImeDecorations& decorations, AColor color) const {
    if (decorations.underlines.empty()) {
        return;
    }
    RenderHints::PushColor restoreColor(renderer);
    renderer.setColor(color);
    for (const auto& rect : decorations.underlines) {
        renderer.rectangle(ASolidBrush{}, rect.p1, rect.p2 - rect.p1);
    }
}
