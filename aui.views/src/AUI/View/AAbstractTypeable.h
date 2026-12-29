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

#pragma once


#include <AUI/Util/ACursorSelectable.h>
#include <AUI/Enum/ATextInputActionIcon.h>
#include <AUI/Enum/ATextInputType.h>
#include "AUI/Common/ATimer.h"
#include "AUI/Render/IRenderer.h"
#include "AUI/Font/IFontView.h"
#include <AUI/Platform/AImeConnection.h>
#include <AUI/Common/AStringView.h>
#include <algorithm>
#include <utility>

/**
 * @brief Base class for AAbstractTypeableView which is template class.
 */
class API_AUI_VIEWS AAbstractTypeable: public ACursorSelectable, public AImeConnection::IClient {
public:
    AAbstractTypeable();
    ~AAbstractTypeable() override;

    void clear() {
        setText({});
    }
    /**
     * @brief Symbols beyond this count are not typed in. 512 by default; no limit in ATextArea.
     */
    void setMaxTextLength(size_t newTextLength) {
        mMaxTextLength = newTextLength;
    }

    void trimText() {
        setText(getText().trim());
    }

    void setCopyable(bool isCopyable) {
        mIsCopyable = isCopyable;
    }

    virtual void setText(const AString& t);

    /**
     * @return true if this typeable should be treated as password.
     */
    [[nodiscard]]
    virtual bool isPasswordField() const noexcept = 0;

    /**
     * @return text input type of this typeable.
     * @see ATextInputType
     */
    [[nodiscard]]
    virtual ATextInputType textInputType() const noexcept = 0;

    /**
     * @see ATextInputActionIcon
     */
    void setTextInputActionIcon(ATextInputActionIcon textInputActionIcon) noexcept {
        mTextInputActionIcon = textInputActionIcon;
    }

    /**
     * @return text input type of this typeable.
     * @see ATextInputActionIcon
     */
    [[nodiscard]]
    ATextInputActionIcon textInputActionIcon() const noexcept {
        return mTextInputActionIcon;
    }

    /**
     * @brief Performs copy operation (CTRL+C) to system clipboard.
     */
    void copyToClipboard() const;

    /**
     * @brief Performs cut operation (CTRL+X) to system clipboard.
     */
    void cutToClipboard();

    /**
     * @brief Performs paste operation (CTRL+V) from system clipboard.
     * @details
     * Effectively:
     * ```cpp
     * paste(AClipboard::pasteFromClipboard());
     * ```
     */
    void pasteFromClipboard();

    /**
     * @brief Performs paste operation (CTRL+V).
     * @param content string to insert
     * @details
     * Performs paste operation at cursor's position. If the view has selection, the selected contents are removed
     * before insertion.
     *
     * After operation, selection is reset and cursor is set to the end of inserted contents.
     */
    void paste(AString content);

    /**
     * @brief Performs move left operation (like AInput::LEFT)
     */
    void moveCursorLeft();

    /**
     * @brief Performs move right operation (like AInput::RIGHT)
     */
    void moveCursorRight();

    /**
     * @brief Performs move up operation (like AInput::UP)
     */
    void moveCursorUp();

    /**
     * @brief Performs move up operation (like AInput::DOWN)
     */
    void moveCursorDown();

    virtual void emitTextChanged(const AString& text) = 0;
    virtual void emitTextChanging(const AString& text) = 0;
    virtual void emitActionButtonPressed() = 0;

    void imePreedit(AImeConnection::Preedit preedit, AOptional<Selection> replacement) override;
    bool imeCommit(AString text, AOptional<Selection> replacement) override;
    void imeCancel() override;
    AOptional<AImeConnection::Surrounding> imeSurrounding() const override;
    bool imeDeleteSurrounding(int offset, unsigned count) override;
    bool imeIsEditable() const noexcept override { return true; }
    bool imeIsPassword() const noexcept override { return isPasswordField(); }

    /** @brief Cancels native and inline preedit before an ordinary editing operation. */
    void cancelImeComposition();

    /** @brief True while the input method has nonempty inline preedit text. */
    [[nodiscard]] bool isComposing() const noexcept {
        return mComposition && !mComposition->preedit.text.empty();
    }

signals:
    /**
     * @brief The user changed text and focused another view or `AAbstractTextField::updateText` is called.
     */
    emits<AString> textChanged;

    /**
     * @brief When the user changed one or more symbols.
     */
    emits<AString> textChanging;

    /**
     * @brief Selection is changed due to user's action or code operation.
     */
    emits<Selection> selectionChanged;

    /**
     * @brief When action button of touchscreen keyboard or AInput::RETURN is pressed.
     */
    emits<> actionButtonPressed;

protected:
    size_t mMaxTextLength = 0x200;
    bool mIsMultiline = false;


    struct Composition {
        AImeConnection::Preedit preedit;
        Selection replacement;
    };
    const AOptional<Composition>& imeComposition() const noexcept { return mComposition; }
    std::u32string imeDisplayText(std::u32string text) const;
    size_t imeDisplayIndex(size_t committedIndex) const;
    size_t imeCursorIndex() const;
    virtual ARect<int> imeCursorRect() = 0;
    virtual void onImeCompositionChanged() = 0;
    virtual bool typeableReplace(Selection range, AStringView text) = 0;

    struct ImeDecorations {
        AVector<ARect<int>> selected;
        AVector<ARect<int>> underlines;
    };

    template<typename Position>
    void appendImeDecorations(ImeDecorations& decorations, std::pair<size_t, size_t> range,
                              const AFontStyle& font, int lineHeight, Position&& position) const {
        const auto& composition = *mComposition;
        for (const auto& span : composition.preedit.spans) {
            const auto begin = std::max(range.first, composition.replacement.begin + span.begin);
            const auto end = std::min(range.second, composition.replacement.begin + span.end);
            if (begin >= end) {
                continue;
            }
            const auto p1 = position(begin);
            const auto p2 = position(end);
            if (span.style == AImeConnection::Span::Style::SELECTED) {
                decorations.selected.push_back({ .p1 = p1, .p2 = { p2.x, p1.y + lineHeight } });
            } else {
                const int y = p1.y + font.getAscenderHeight() + 2 * font.getDescenderHeight();
                decorations.underlines.push_back({ .p1 = { p1.x, y }, .p2 = { p2.x, y + 1 } });
            }
        }
    }

    void drawImeUnderlines(IRenderer& renderer, const ImeDecorations& decorations, AColor color) const;
protected:
    bool isCursorBlinkVisible() const {
        return mCursorBlinkVisible;
    }

    void updateCursorBlinking();

    virtual void typeableErase(size_t begin, size_t end) = 0;

    /**
     * Inserts string.
     * @return true, if successfully inserted; false otherwise
     * @details
     * When insert could not be completed (i.e. isValidText discarded the new string contents), the state is left
     * unchanged as like if <code>typeableInsert</code> have not been called.
     */
    [[nodiscard]]
    virtual bool typeableInsert(size_t at, const AString& toInsert) = 0;

    /**
     * Inserts string.
     * @return true, if successfully inserted; false otherwise
     * When insert could not be completed (i.e. isValidText discarded the new string contents), the state is left
     * unchanged as like if <code>typeableInsert</code> have not been called.
     */
    [[nodiscard]]
    virtual bool typeableInsert(size_t at, AChar toInsert) = 0;
    virtual size_t typeableFind(AChar c, size_t startPos = -1) = 0;
    virtual size_t typeableReverseFind(AChar c, size_t startPos = -1) = 0;
    virtual void updateSelectionOnTextSet(const AString& t);

    virtual void onCursorIndexChanged() = 0;


    /**
     * Char enter implementation. Should be called in onCharEntered.
     * @param c
     */
    void enterChar(AChar c);

    AMenuModel composeContextMenuImpl();
    void handleKey(AInput::Key key);

private:
    _<ATimer> mBlinkTimer = blinkTimer();

    /**
     * @see ATextInputActionIcon
     */
    ATextInputActionIcon mTextInputActionIcon = ATextInputActionIcon::DEFAULT;
    unsigned mCursorBlinkCount = 0;
    bool mCursorBlinkVisible = true;
    bool mTextChangedFlag = false;
    bool mIsCopyable = true;
    AOptional<Composition> mComposition;
    Selection imeReplacement() const { return mComposition ? mComposition->replacement : selection(); }

private:
    static _<ATimer> blinkTimer();

    template<aui::derived_from<AView> Super>
    friend class AAbstractTypeableView;

    virtual void typeableInvalidateFont() = 0;
    void drawCursorImpl(IRenderer& renderer, glm::ivec2 position, unsigned lineHeight);

    void fastenSelection();
    void eraseSelection();
};


