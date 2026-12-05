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

#include <AUI/Platform/AClipboard.h>
#include <AUI/Platform/ASurface.h>
#include "AAbstractTextField.h"


#include "AUI/Platform/APlatform.h"
#include "AUI/Platform/ADesktop.h"
#include "ATextBase.h"
#include <AUI/Util/AMetric.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Render/RenderHints.h>


AAbstractTextField::AAbstractTextField() {
}

AAbstractTextField::~AAbstractTextField() {
    cancelImeComposition();
}

bool AAbstractTextField::handlesNonMouseNavigation() {
    return true;
}


AMinMaxAxis AAbstractTextField::onComputeIntrinsicMinMaxAxis(int height) {
    return {
        .min = 100,
        .max = 100,
    };
}


void AAbstractTextField::render(ARenderContext ctx) {
    AView::render(ctx);

    prerenderStringIfNeeded(ctx.render);

    AStaticVector<ARect<int>, 1> selectionRects;
    const int baselineY = getVerticalAlignmentOffset();
    // selection and cursor cover the same area as text does: ascender, descender and the descender mirrored above the
    // ascender, see AFontStyle::getBaselineY.
    const int lineTop = baselineY - getFontStyle().getAscenderHeight() - getFontStyle().getDescenderHeight();
    const int lineHeight = getFontStyle().getTextBlockHeight() + 1;
    const bool composing = isComposing();
    if (!composing && hasSelection()) {
        auto s = selection();
        auto beginPos = getPosByIndex(s.begin).x;
        auto endPos = getPosByIndex(s.end).x;
        selectionRects.push_back(ARect<int>::fromTopLeftPositionAndSize(
            { mPadding.left + beginPos, lineTop },
            { endPos - beginPos, lineHeight }));
    }
    ImeDecorations decorations;
    if (composing) {
        appendImeDecorations(decorations, { 0, displayLength() }, getFontStyle(), lineHeight, [&](size_t index) {
            return glm::ivec2 { getDisplayPosByIndex(index).x + mPadding.left, lineTop };
        });
    }
    if (composing) {
        drawSelectionBeforeAndAfter(ctx.render, decorations.selected, [&] { doDrawString(ctx.render); });
    } else {
        drawSelectionBeforeAndAfter(ctx.render, selectionRects, [&] { doDrawString(ctx.render); });
    }
    drawImeUnderlines(ctx.render, decorations, textColor());
    if (!mIsEditable) {
        return;
    }
    drawCursor(ctx.render, { mAbsoluteCursorPos + mPadding.left, lineTop }, lineHeight);
}

void AAbstractTextField::doDrawString(IRenderer& render) {
    if (!mPrerenderedString) {
        return;
    }
    RenderHints::PushState m(render);

    render.translate(
            {mPadding.left - mHorizontalScroll + mTextAlignOffset, getVerticalAlignmentOffset()});
    render.setColor(textColor());
    mPrerenderedString->draw();
}


void AAbstractTextField::setText(const AString& t) {
    cancelImeComposition();
    mHorizontalScroll = 0;
    auto utf32t = t.encode(AStringEncoding::UTF32);
    mContents = {reinterpret_cast<const char32_t*>(utf32t.data()), utf32t.size() / sizeof(char32_t)};
    invalidateFont();
    if (t.empty()) {
        clearSelection();
    }

    mCursorIndex = utf32t.size() / sizeof(char32_t);
    onCursorIndexChanged();
    updateCursorBlinking();
    emit textChanged(t);
}

void AAbstractTextField::setSuffix(const AString& s) {
    mSuffix = s;
    invalidateFont();
}

std::u32string AAbstractTextField::getDisplayText() {
    if (mIsPasswordTextField) {
        return std::u32string(displayLength(), U'•');
    }
    return imeDisplayText(mContents);
}

size_t AAbstractTextField::displayLength() const {
    auto result = mContents.length();
    if (isComposing()) {
        const auto& composition = *imeComposition();
        result -= composition.replacement.end - composition.replacement.begin;
        result += composition.preedit.text.length();
    }
    return result;
}

void AAbstractTextField::cursorSelectableRedraw() {
    redraw();
}

AString AAbstractTextField::getText() const {
    return AString(mContents);
}

void AAbstractTextField::typeableErase(size_t begin, size_t end) {
    if (!mIsEditable) {
        return;
    }
    if (begin >= mContents.length()) {
        return;
    }
    mContents.erase(mContents.begin() + begin, mContents.begin() + end);
}

bool AAbstractTextField::typeableInsert(size_t at, const AString& toInsert) {
    if (!mIsEditable) {
        return false;
    }
    auto u32str = toInsert.encode(AStringEncoding::UTF32);
    mContents.insert(at, reinterpret_cast<const char32_t*>(u32str.data()), u32str.size() / sizeof(char32_t));
    if (!isValidText(mContents)) {
        mContents.erase(at, u32str.size() / sizeof(char32_t)); // undo insert
        return false;
    }
    return true;
}

bool AAbstractTextField::typeableReplace(Selection range, AStringView text) {
    if (!mIsEditable) {
        return false;
    }
    auto candidate = mContents;
    const auto characters = text.utf8();
    candidate.replace(candidate.begin() + range.begin, candidate.begin() + range.end,
                      characters.begin(), characters.end());
    if (!isValidText(candidate)) {
        return false;
    }
    mContents.swap(candidate);
    return true;
}

void AAbstractTextField::onImeCompositionChanged() {
    invalidateFont();
    onCursorIndexChanged();
    redraw();
}

ARect<int> AAbstractTextField::imeCursorRect() {
    onCursorIndexChanged();
    const int top = getVerticalAlignmentOffset() - getFontStyle().getAscenderHeight() -
                    getFontStyle().getDescenderHeight();
    return ARect<int>::fromTopLeftPositionAndSize(
        { mAbsoluteCursorPos + mPadding.left, top }, { 1, getFontStyle().getTextBlockHeight() + 1 });
}

bool AAbstractTextField::typeableInsert(size_t at, AChar toInsert) {
    if (!mIsEditable) {
        return false;
    }
    mContents.insert(at, 1, toInsert);
    if (!isValidText(mContents)) {
        mContents.erase(at, 1); // undo insert
        return false;
    }
    return true;
}

size_t AAbstractTextField::typeableFind(AChar c, size_t startPos) {
    return mContents.find(c, startPos);
}

size_t AAbstractTextField::typeableReverseFind(AChar c, size_t startPos) {
    return mContents.rfind(c, startPos);
}

size_t AAbstractTextField::length() const {
    return mContents.length();
}

void AAbstractTextField::invalidateFont() {
    mPrerenderedString = nullptr;
    mTextLayoutHelper = {};
}

void AAbstractTextField::onCharEntered(AChar c) {
    mCursorIndex = std::min(mCursorIndex, static_cast<unsigned int> (mContents.size()));
    if (c == '\n' || c == '\r')
        return;
    AView::onCharEntered(c);
    auto contentsCopy = mContents;
    auto cursorIndexCopy = mCursorIndex;

    enterChar(c);
    if (!isValidText(mContents)) {
        mContents = std::move(contentsCopy);
        mCursorIndex = cursorIndexCopy;
        ADesktop::playSystemSound(ADesktop::SystemSound::ASTERISK);
    }
    emit textChanging(AString(mContents));
}

void AAbstractTextField::prerenderStringIfNeeded(IRenderer& render) {
    if (!mPrerenderedString) {
        auto text = getDisplayText() + mSuffix.toUtf32();
        updateTextAlignOffset();
        if (!text.empty()) {
            auto canvas = render.newMultiStringCanvas(getFontStyle());
            canvas->enableCachingForTextLayoutHelper();
            switch (getFontStyle().align) {
                case ATextAlign::LEFT:
                    canvas->addString({0, 0}, text);
                    break;
                case ATextAlign::CENTER:
                    canvas->addString({0, 0}, text);
                    break;

                case ATextAlign::RIGHT:
                    canvas->addString({0, 0}, text);
                    break;

                case ATextAlign::JUSTIFY:
                    // justify cannot be handled here
                    break;
            }
            mTextLayoutHelper = canvas->getTextLayoutHelper();
            mPrerenderedString = canvas->finalize();
        } else {
            mTextLayoutHelper = {};
        }
        onCursorIndexChanged();
    }
}

void AAbstractTextField::updateTextAlignOffset() {
    switch (getFontStyle().align) {
        case ATextAlign::JUSTIFY:
        case ATextAlign::LEFT:
            mTextAlignOffset = 0;
            return;
        default:
            break;
    }

    auto w = getPosByIndexAbsolute(displayLength());
    if (w >= getContentWidth()) {
        mTextAlignOffset = 0; // unbreak the scroll
        return;
    }

    switch (getFontStyle().align) {
        case ATextAlign::CENTER:
            mTextAlignOffset = (getContentWidth() - w) / 2;
            return;

        case ATextAlign::RIGHT:
            mTextAlignOffset = getContentWidth() - w;
            return;

        default:
            break;
    }
}
void AAbstractTextField::commitStyle() {
    AAbstractTypeableView::commitStyle();
    onCursorIndexChanged();
}

bool AAbstractTextField::isValidText(std::u32string_view text) {
    return true;
}

AString AAbstractTextField::toString() const {
    return AString(mContents);
}

void AAbstractTextField::onLayout(glm::ivec2 size) {
    AView::onLayout(size);
    onCursorIndexChanged(); // cursor and horizontal scroll should respond to size changes.
}

unsigned AAbstractTextField::cursorIndexByPos(glm::ivec2 pos) {
    return mTextLayoutHelper.posToIndexFixedLineHeight(glm::ivec2{ pos.x - mPadding.left + mHorizontalScroll - mTextAlignOffset, 0 },
                                                       getFontStyle());
}

glm::ivec2 AAbstractTextField::getPosByIndex(size_t index) {
    return getDisplayPosByIndex(imeDisplayIndex(index));
}

glm::ivec2 AAbstractTextField::getDisplayPosByIndex(size_t index) {
    int x = getPosByIndexAbsolute(index);
    return { -mHorizontalScroll + x + mTextAlignOffset, 0 };
}

int AAbstractTextField::getPosByIndexAbsolute(size_t index) {
    if (auto r = mTextLayoutHelper.indexToPos(0, index)) [[unlikely]] {
        return r->x;
    }
    // fallback as a slower implementation.
    return int(getFontStyle().getWidth(getDisplayText().substr(0, index)));
}

void AAbstractTextField::onCursorIndexChanged() {
    updateTextAlignOffset();
    auto absoluteCursorPos = getDisplayPosByIndex(imeCursorIndex()).x;

    if (absoluteCursorPos < 0)
    {
        mHorizontalScroll += absoluteCursorPos;
        absoluteCursorPos = 0;
    }
    else if (absoluteCursorPos >= this->getContentWidth())
    {
        mHorizontalScroll += absoluteCursorPos - this->getContentWidth();
        absoluteCursorPos = this->getContentWidth() - 1 /* -1 for cursor width */;
    } else if (!isComposing() && hasSelection() && selection().end == mCursorIndex) {
        // apply -1 offset to cursor if cursor stays at the end of selection so it covers selection.
        absoluteCursorPos -= 1;
    }
    mAbsoluteCursorPos = absoluteCursorPos;
    const auto displayLength = this->displayLength();
    auto horizontalScroll = glm::clamp(mHorizontalScroll, 0, glm::max(int(getDisplayPosByIndex(displayLength).x - this->getContentWidth()) + mHorizontalScroll, 0));
    if (horizontalScroll != mHorizontalScroll) {
        mAbsoluteCursorPos += mHorizontalScroll - horizontalScroll;
        mHorizontalScroll = horizontalScroll;
    }
}

void AAbstractTextField::refreshFocusedImeConnection() {
    if (!hasFocus()) {
        return;
    }
    if (auto window = getWindow()) {
        window->refreshImeConnection();
    }
}

glm::ivec2 AAbstractTextField::getCursorPosition() {
    return {mAbsoluteCursorPos, 0};
}

int AAbstractTextField::getVerticalAlignmentOffset() noexcept {
    return getFontStyle().getBaselineY(getPadding().top, getContentHeight(), mVerticalAlign);
}

IInspectable::DebugInspectorInfo AAbstractTextField::debugInspectorInfo() {
    auto info = AView::debugInspectorInfo();
    info.push_back({ "text", getText() });
    return info;
}
