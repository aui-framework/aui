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
// Created by alex2 on 5/22/2021.
//

#include <limits>
#include <range/v3/all.hpp>
#include "ATextArea.h"
#include "AScrollArea.h"
#include "AUI/Traits/algorithms.h"
#include "AButton.h"
#include <AUI/Util/AWordWrappingEngineImpl.h>

// Public inline ATextBase measurement also needs this specialization in shared-library consumers.
template API_AUI_VIEWS void AWordWrappingEngine<std::list<_unique<aui::detail::TextBaseEntry>>>::performLayout(
    const glm::ivec2& offset, const glm::ivec2& size, bool writePositions);

namespace {

    class WhitespaceEntry final : public aui::detail::TextBaseEntry {
    private:
        IFontView* mText;
        size_t mCount;
        glm::ivec2 mPosition{};

    public:
        friend class ::ATextArea;

        WhitespaceEntry(IFontView* text, size_t count) : mText(text), mCount(count) {
            AUI_ASSERT(mCount > 0);
        }

        glm::ivec2 getSize() override {
            AUI_ASSERT(mCount > 0);
            return {mText->getFontStyle().getSpaceWidth() * mCount, mText->getFontStyle().size};
        }

        void setPosition(glm::ivec2 position) override {
            Entry::setPosition(position);
            mPosition = position;
        }

        bool escapesEdges() override {
            return true;
        }

        ~WhitespaceEntry() override = default;

        size_t getCharacterCount() override {
            AUI_ASSERT(mCount > 0);
            return mCount;
        }

        glm::ivec2 getPosByIndex(size_t characterIndex) override {
            return mPosition + glm::ivec2{mText->getFontStyle().getSpaceWidth() * characterIndex, 0};
        }

        void appendTo(std::u32string& dst) override {
            AUI_REPEAT(mCount) {
                dst += ' ';
            }
        }

        void erase(size_t begin, AOptional<size_t> end) override {
            auto eraseCount = end.valueOr(mCount) - begin;
            AUI_ASSERT(mCount > eraseCount);
            mCount -= eraseCount;
        }

        HitTestResult hitTest(glm::ivec2 position) override {
            position -= mPosition;
            auto size = getSize();
            if (glm::all(glm::greaterThanEqual(position, glm::ivec2(0))) &&
                glm::all(glm::lessThanEqual(position, size))) {
                // click at the left or right corner
                return size_t((mCount * position.x * 2 + mText->getFontStyle().getSpaceWidth()) / size.x / 2);
            }
            return std::nullopt;
        }
    };

    class NextLineEntry final : public aui::detail::NextLineEntry {
    public:
        friend class ATextArea;

        using aui::detail::NextLineEntry::NextLineEntry;

        glm::ivec2 getPosByIndex(size_t characterIndex) override {
            return mPosition;
        }

        void setPosition(glm::ivec2 position) override {
            Entry::setPosition(position);
            mPosition = position;
        }

    private:
        glm::ivec2 mPosition{};
    };

    class WordEntry final : public aui::detail::WordEntry {
    public:
        friend class ATextArea;

        using aui::detail::WordEntry::WordEntry;

        HitTestResult hitTest(glm::ivec2 position) override {
            position -= mPosition;
            auto lineHeight = int(mText->getFontStyle().getLineHeight()) / 2;
            if (position.y < -lineHeight) {
                return StopLineScanningHint{};
            }
            if (position.y > lineHeight) {
                return std::nullopt;
            }
            for (auto it = mWord.begin(); it != mWord.end(); ++it) {
                const int characterWidth = static_cast<int>(mText->getFontStyle().getWidth(it, std::next(it)));
                if (position.x <= characterWidth) {
                    bool rightHalf = position.x > characterWidth / 2;
                    return static_cast<size_t>(std::distance(mWord.begin(), it + (rightHalf ? 1 : 0)));
                }
                position.x -= characterWidth;
            }
            return std::nullopt;
        }
    };


    constexpr auto stringToEntriesView(ATextArea* thiz) {
        return ranges::views::filter([](char32_t c) { return c != '\r'; })
               | ranges::views::chunk_by([](char32_t prev, char32_t next) {
            if (prev == '\n' || next == '\n') {
                return false;
            }
            if (next == ' ' && prev != ' ') {
                return false;
            }
            if (next != ' ' && prev == ' ') {
                return false;
            }
            return true;
        })
               | ranges::views::transform([thiz](ranges::range auto chars) -> _unique<aui::detail::TextBaseEntry> {
            AUI_ASSERT(!chars.empty());
            if (chars.front() == ' ') {
                return std::make_unique<WhitespaceEntry>(thiz, std::distance(chars.begin(), chars.end()));
            }
            if (chars.front() == '\n') {
                return std::make_unique<NextLineEntry>(thiz);
            }
            std::u32string u32str(chars.begin(), chars.end());
            return std::make_unique<WordEntry>(thiz, AString(u32str));
        });
    }
}


ATextArea::ATextArea() {
    mIsMultiline = true;
    // a text area holds text of any length; the 512 symbols of the single-line fields silently ate the input
    mMaxTextLength = std::numeric_limits<size_t>::max();
}

ATextArea::ATextArea(const AString& text) :
        ATextArea() {
    setText(text);
}

void ATextArea::setText(const AString& t) {
    cancelImeComposition();
    std::u32string u32str = t.toUtf32();
    auto entries = u32str
                   | stringToEntriesView(this)
                   | ranges::to<Entries>();
    mEngine.setEntries(std::move(entries));

    AAbstractTypeable::setText(t);
    performLayout();
    mCompiledText = t;
}

ATextArea::~ATextArea() {
    cancelImeComposition();

}

AMinMaxAxis ATextArea::onComputeIntrinsicMinMaxAxis(int widthConstraint) {
    auto minMax = ATextBase::onComputeIntrinsicMinMaxAxis(widthConstraint);

    int minContentWidth = 0;
    for (const auto& entry : mEngine.entries()) {
        if (entry->forcesNextLine() || entry->escapesEdges()) {
            continue;
        }
        minContentWidth = glm::max(minContentWidth, entry->getSize().x);
    }

    minMax.min = minContentWidth;
    return minMax;
}

AString ATextArea::toString() const {
    return text();
}

AString ATextArea::getText() const {
    if (!mCompiledText) {
        std::u32string compiledText;
        compiledText.reserve(length());
        for (const auto& e: entities()) {
            e->appendTo(compiledText);
        }
        mCompiledText.emplace(AString(compiledText));
    }
    return *mCompiledText;
}

std::u32string ATextArea::getDisplayText() {
    std::u32string compiledText;
    compiledText.reserve(length());
    for (const auto& e: entities()) {
        e->appendTo(compiledText);
    }
    return imeDisplayText(std::move(compiledText));
}

void ATextArea::onImeCompositionChanged() {
    if (isComposing()) {
        if (!mImeCommittedEntries) {
            mImeCommittedEntries.emplace(std::move(mEngine.entries()));
        }
        mEngine.setEntries(compositionEntries());
    } else if (mImeCommittedEntries) {
        mEngine.setEntries(std::move(*mImeCommittedEntries));
        mImeCommittedEntries.reset();
    }
    invalidateFont();
    onCursorIndexChanged();
    redraw();
}

ATextArea::Entries ATextArea::compositionEntries() {
    // Rebuilding the entries from the display text would split them only at spaces, merging a run of committed CJK
    // into one word that cannot wrap. Keep the committed boundaries and put the preedit between them, as a commit
    // does.
    const auto& composition = *imeComposition();
    const auto [begin, end] = composition.replacement;
    Entries result;
    auto append = [&](const std::u32string& text) {
        for (auto&& entry : text | stringToEntriesView(this)) {
            result.push_back(std::move(entry));
        }
    };
    bool preeditAppended = false;
    auto appendPreedit = [&] {
        if (!std::exchange(preeditAppended, true)) {
            append(composition.preedit.text);
        }
    };
    size_t entryBegin = 0;
    std::u32string text;
    for (const auto& entry : *mImeCommittedEntries) {
        text.clear();
        entry->appendTo(text);
        const size_t entryEnd = entryBegin + text.size();
        if (entryBegin < begin) {
            append(text.substr(0, std::min<size_t>(begin, entryEnd) - entryBegin));
        }
        if (begin <= entryEnd) {
            appendPreedit();
        }
        if (end < entryEnd) {
            append(text.substr(std::max<size_t>(end, entryBegin) - entryBegin));
        }
        entryBegin = entryEnd;
    }
    appendPreedit();
    return result;
}

bool ATextArea::typeableReplace(Selection range, AStringView text) {
    if (range.begin != range.end) {
        typeableErase(range.begin, range.end);
    }
    return insertText(range.begin, text);
}

void ATextArea::typeableErase(size_t begin, size_t end) {
    auto resolvedBegin = getLeftEntity(begin);
    if (resolvedBegin.iterator == entities().end()) {
        return;
    }
    mCompiledText.reset();
    AUI_DEFER { performLayout(); };
    auto resolvedEnd = getLeftEntity(end - begin, resolvedBegin);
    if (resolvedBegin.iterator == resolvedEnd.iterator) [[likely]] {
        if (resolvedBegin.relativeIndex == 0 &&
            resolvedEnd.relativeIndex == (*resolvedEnd.iterator)->getCharacterCount()) [[unlikely]] {
            entities().erase(resolvedBegin.iterator);
            return;
        }
        (*resolvedBegin.iterator)->erase(resolvedBegin.relativeIndex, resolvedEnd.relativeIndex);
        return;
    }

    if (resolvedBegin.relativeIndex != 0) [[likely]] {
        (*resolvedBegin.iterator)->erase(resolvedBegin.relativeIndex, std::nullopt);
        resolvedBegin = {.iterator = std::next(resolvedBegin.iterator), .relativeIndex = 0};
    } else {
        if (resolvedBegin.relativeIndex == (*resolvedBegin.iterator)->getCharacterCount()) {
            resolvedBegin = {.iterator = std::next(resolvedBegin.iterator), .relativeIndex = 0};
        }
    }

    if (resolvedEnd.iterator != entities().end()) {
        if (resolvedEnd.relativeIndex != (*resolvedEnd.iterator)->getCharacterCount()) {
            (*resolvedEnd.iterator)->erase(0, resolvedEnd.relativeIndex);
            resolvedEnd = {.iterator = resolvedEnd.iterator, .relativeIndex = 0};
        } else {
            resolvedEnd = {.iterator = std::next(resolvedEnd.iterator), .relativeIndex = 0};
        }
    }


    entities().erase(resolvedBegin.iterator, resolvedEnd.iterator);
}

bool ATextArea::typeableInsert(size_t at, const AString& toInsert) {
    return insertText(at, toInsert);
}

bool ATextArea::insertText(size_t at, AStringView text) {
    mCompiledText.reset();
    auto [target, relativeIndex] = getLeftEntity(at);
    if (target != entities().end()) {
        if ((*target)->getCharacterCount() == relativeIndex) {
            target++;
            relativeIndex = 0;
        }
        target = splitIfNecessary({ target, relativeIndex });
    }
    auto characters = text.utf8();
    for (auto i : characters | stringToEntriesView(this)) {
        target = std::next(entities().insert(target, std::move(i)));
    }

    return true;
}

ATextArea::Iterator ATextArea::splitIfNecessary(EntityQueryResult at) {
    auto& [target, relativeIndex] = at;
    if (relativeIndex > 0) {
        if (auto leftWord = _cast<WordEntry>(*target)) {
            auto rightString = std::make_unique<WordEntry>(this, leftWord->getWord().substr(relativeIndex));
            leftWord->getWord().resize(relativeIndex);
            target = entities().insert(std::next(target), std::move(rightString));
        }
        if (auto leftWord = _cast<WhitespaceEntry>(*target)) {
            auto rightString = std::make_unique<WhitespaceEntry>(this, leftWord->mCount - relativeIndex);
            leftWord->mCount = relativeIndex;
            target = entities().insert(std::next(target), std::move(rightString));
        }
    }
    return target;
}

bool ATextArea::typeableInsert(size_t at, AChar toInsert) {
    mCompiledText.reset();
    AUI_DEFER { performLayout(); };
    auto entity = getLeftEntity(at);

    auto insertImpl = [&]<aui::factory<_unique<aui::detail::TextBaseEntry>> NewEntity, typename Append>(
            NewEntity&& newEntity, Append&& append) {
        tryAgain:
        if (entity.iterator == entities().end()) {
            entities().insert(entity.iterator, newEntity());
            return;
        }
        using T = std::decay_t<decltype(*newEntity())>;
        if constexpr (!std::is_null_pointer_v<Append>) {
            if (auto c = _cast<T>(*entity.iterator)) {
                append(*c);
                return;
            }
        }
        if ((*entity.iterator)->getCharacterCount() == entity.relativeIndex) {
            entity.iterator++;
            entity.relativeIndex = 0;
            goto tryAgain;
        }

        entity.iterator = splitIfNecessary(entity);
        entities().insert(entity.iterator, newEntity());
    };

    if (toInsert == ' ') {
        insertImpl([&] { return std::make_unique<WhitespaceEntry>(this, 1); },
                   [](WhitespaceEntry& e) { e.mCount += 1; });
        return true;
    }
    if (toInsert == '\n') {
        insertImpl([&] { return std::make_unique<NextLineEntry>(this); },
                   nullptr);
        return true;
    }

    insertImpl([&] { return std::make_unique<WordEntry>(this, AString(1, toInsert)); },
               [&](WordEntry& e) { e.getWord().insert(e.getWord().begin() + entity.relativeIndex, toInsert); });
    return true;
}

size_t ATextArea::typeableFind(AChar c, size_t startPos) {
    for (auto [it, relativeIndex] = getLeftEntity(startPos);
         it != entities().end(); startPos += (*it)->getCharacterCount() - relativeIndex, ++it, relativeIndex = 0) {
        if (relativeIndex == 0) {
            if (c == ' ') {
                if (_cast<WhitespaceEntry>(*it)) {
                    return startPos;
                }
            }
            if (c == '\n') {
                if (_cast<NextLineEntry>(*it)) {
                    return startPos;
                }
            }
        }
        if (auto w = _cast<WordEntry>(*it)) {
            if (auto index = w->getWord().find(c, relativeIndex); index != AString::NPOS) {
                return startPos + index;
            }
        }
    }
    return AString::NPOS;
}

size_t ATextArea::typeableReverseFind(AChar c, size_t startPos) {
    for (auto [it, relativeIndex] = getLeftEntity(startPos);
         it != entities().end(); startPos -= relativeIndex, --it, relativeIndex = (*it)->getCharacterCount()) {
        if (relativeIndex == 1) {
            if (c == ' ') {
                if (_cast<WhitespaceEntry>(*it)) {
                    return startPos - relativeIndex;
                }
            }
            if (c == '\n') {
                if (_cast<NextLineEntry>(*it)) {
                    return startPos - relativeIndex;
                }
            }
        }
        if (auto w = _cast<WordEntry>(*it)) {
            if (auto index = w->getWord().rfind(c, relativeIndex); index != AString::NPOS) {
                return startPos - index;
            }
        }
        if (it == entities().begin()) {
            break;
        }
    }
    return AString::NPOS;
}

void ATextArea::onCharEntered(AChar c) {
    AAbstractTypeableView<ATextBase>::onCharEntered(c);
    enterChar(c);
    if (textChanging) emit textChanging(text());
}

size_t ATextArea::length() const {
    return ranges::accumulate(entities(), size_t(0), std::plus<>{}, [](const _unique<aui::detail::TextBaseEntry>& e) {
        return e->getCharacterCount();
    });
}

unsigned int ATextArea::cursorIndexByPos(glm::ivec2 pos) {
    unsigned accumulator = 0;
    for (const auto& e: mEngine.entries()) {
        auto result = e->hitTest(pos);
        if (std::holds_alternative<aui::detail::TextBaseEntry::StopLineScanningHint>(
                result)) { // we came way below this line.
            if (accumulator > 0) {
                return accumulator - 1;
            }
            return accumulator;
        }
        if (auto offset = std::get_if<size_t>(&result)) {
            return accumulator + *offset;
        }
        accumulator += e->getCharacterCount();
    }
    return accumulator;
}

glm::ivec2 ATextArea::getPosByIndex(size_t index) {
    performLayout();
    if (mImeCommittedEntries) {
        return getDisplayPosByIndex(imeDisplayIndex(index)) - mPadding.leftTop();
    }
    return getCommittedPosByIndex(index);
}

glm::ivec2 ATextArea::getCommittedPosByIndex(size_t index) {
    auto [it, relativeIndex] = getLeftEntity(index);
    if (it == entities().end()) {
        if (it == entities().begin()) {
            return {0, 0};
        }
        it = std::prev(it);
    }
    return (*it)->getPosByIndex(glm::min(relativeIndex, (*it)->getCharacterCount())) - mPadding.leftTop();
}

int ATextArea::imeVerticalOffset() {
    if (mVerticalAlign != VerticalAlign::MIDDLE) {
        return 0;
    }
    const int textHeight =
        measure(AConstraints::fixedInline(getContentWidth() + getPadding().horizontal())).y - getPadding().vertical();
    return (getContentHeight() - textHeight) / 2;
}

glm::ivec2 ATextArea::getDisplayPosByIndex(size_t index) {
    performLayout();
    const auto& entries = mEngine.entries();
    const auto offset = glm::ivec2{ 0, imeVerticalOffset() };
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        const auto count = (*it)->getCharacterCount();
        if (index < count) {
            return (*it)->getPosByIndex(index) + offset;
        }
        if (index == count) {
            auto next = std::next(it);
            if (next != entries.end() && !(*next)->forcesNextLine()) {
                return (*next)->getPosByIndex(0) + offset;
            }
            return (*it)->getPosByIndex(count) + offset;
        }
        index -= count;
    }
    return mPadding.leftTop() + offset;
}

void ATextArea::updateCursorPosition() {
    mCursorPosition = getDisplayPosByIndex(imeCursorIndex()) - mPadding.leftTop();
}

ARect<int> ATextArea::imeCursorRect() {
    return ARect<int>::fromTopLeftPositionAndSize(
        mCursorPosition + mPadding.leftTop(),
        { 1, getFontStyle().size + getFontStyle().getDescenderHeight() });
}

glm::ivec2 ATextArea::getCursorPosition() {
    return mCursorPosition;
}

void ATextArea::onCursorIndexChanged() {
    updateCursorPosition();
    AUI_NULLSAFE(findScrollArea())->scrollTo(
                ARect<int>::fromTopLeftPositionAndSize(
                    getPositionInWindow() + mCursorPosition + mPadding.leftTop(),
                    { 1, getFontStyle().size + getFontStyle().getDescenderHeight() }));
}

void ATextArea::onLayout(glm::ivec2 size) {
    ATextBase::onLayout(size);
    onCursorIndexChanged();
    if (auto scrollArea = findScrollArea()) {
        for (const auto& scrollbar: {scrollArea->horizontalScrollbar(), scrollArea->verticalScrollbar()}) {
            if (!scrollbar) {
                continue;
            }

            mUpdatedMaxScrollSignal = connect(scrollbar->updatedMaxScroll, this, [this] {
                AObject::disconnect();
                AUI_NULLSAFE(findScrollArea())->scrollTo(ARect<int>::fromTopLeftPositionAndSize(
                            getPositionInWindow() + mCursorPosition + mPadding.leftTop(),
                            { 1, getFontStyle().size + getFontStyle().getDescenderHeight() }));
            });
        }
    }
}

void ATextArea::render(ARenderContext context) {
    AViewContainerBase::render(context);
    if (mImeCommittedEntries) {
        renderImeComposition(context);
        return;
    }
    AStaticVector<ARect<int>, 3> selectionRects;
    if (hasSelection() && hasFocus()) {
        auto s = selection();
        auto beginPos = getCommittedPosByIndex(s.begin) + mPadding.leftTop();
        auto endPos = getCommittedPosByIndex(s.end) + mPadding.leftTop();
        const auto LINE_RENDER_HEIGHT = int(getFontStyle().size) + getFontStyle().getDescenderHeight();
        const auto LEFT_POS = mPadding.left;
        const auto RIGHT_POS = getWidth() - mPadding.right;

        if (beginPos.y == endPos.y) {
            selectionRects.push_back(ARect<int>{
                .p1 = beginPos,
                .p2 = { endPos.x, beginPos.y + LINE_RENDER_HEIGHT }
            });
        } else {
            selectionRects.push_back(ARect<int>{
                .p1 = beginPos,
                .p2 = { RIGHT_POS, beginPos.y + LINE_RENDER_HEIGHT }
            });
            if (endPos.y > beginPos.y + LINE_RENDER_HEIGHT) {
                selectionRects.push_back(ARect<int>{
                    .p1 = { LEFT_POS, beginPos.y + LINE_RENDER_HEIGHT },
                    .p2 = { RIGHT_POS, endPos.y }
                });
            }
            selectionRects.push_back(ARect<int>{
                .p1 = { LEFT_POS, endPos.y },
                .p2 = { endPos.x, endPos.y + LINE_RENDER_HEIGHT }
            });
        }
    }
    drawSelectionBeforeAndAfter(context.render, selectionRects, [&] {
        doDrawString(context);
    });

    drawCursor(context.render, mCursorPosition + mPadding.leftTop());
}

void ATextArea::renderImeComposition(ARenderContext context) {
    const int verticalOffset = imeVerticalOffset();
    const int lineHeight = getFontStyle().size + getFontStyle().getDescenderHeight();
    ImeDecorations decorations;
    size_t entryBegin = 0;
    for (const auto& entry : mEngine.entries()) {
        const auto count = entry->getCharacterCount();
        if (!entry->forcesNextLine()) {
            appendImeDecorations(
                decorations, { entryBegin, entryBegin + count }, getFontStyle(), lineHeight, [&](size_t index) {
                    return entry->getPosByIndex(index - entryBegin) + glm::ivec2 { 0, verticalOffset };
                });
        }
        entryBegin += count;
    }
    drawSelectionBeforeAndAfter(context.render, decorations.selected, [&] { doDrawString(context); });
    drawImeUnderlines(context.render, decorations, textColor());
    drawCursor(context.render, mCursorPosition + mPadding.leftTop());
}

bool ATextArea::capturesFocus() {
    return true;
}

ATextArea::EntityQueryResult ATextArea::getLeftEntity(size_t index) {
    return getLeftEntity(index, {.iterator = entities().begin(), .relativeIndex = 0});
}

ATextArea::EntityQueryResult ATextArea::getLeftEntity(size_t index, EntityQueryResult from) {
    index += from.relativeIndex;
    for (auto it = from.iterator; it != entities().end(); ++it) {
        auto characterCount = (*it)->getCharacterCount();
        if (index > characterCount) {
            index -= characterCount;
            continue;
        }
        return {it, index};
    }
    if (!entities().empty()) {
        return {std::prev(entities().end()), index};
    }
    return {entities().end(), 0};
}

AScrollArea* ATextArea::findScrollArea() {
    for (auto parent = getParent(); parent != nullptr; parent = parent->getParent()) {
        if (auto scrollArea = dynamic_cast<AScrollArea*>(parent)) {
            return scrollArea;
        }
    }
    return nullptr;
}

void ATextArea::fillStringCanvas(const _<IRenderer::IMultiStringCanvas>& canvas) {
    auto ascender = glm::ivec2 {0,
                                getFontStyle().getAscenderHeight() + getFontStyle().getDescenderHeight()
    };
    const int textHeight =
        this->measure(AConstraints::fixedInline(getContentWidth() + getPadding().horizontal())).y - getPadding().vertical();
    if (mVerticalAlign == VerticalAlign::MIDDLE) {
        ascender.y += (getContentHeight() - textHeight) / 2;
    }

    auto wordEntries = mEngine.entries()
                       | ranges::views::transform([](const _unique<aui::detail::TextBaseEntry>& e) {
        return _cast<aui::detail::WordEntry>(e);
    })
                       | ranges::views::filter([](auto ptr) { return ptr != nullptr; })
                       | ranges::views::transform([](auto ptr) -> aui::detail::WordEntry& { return *ptr; });

    for (auto& wordEntry: wordEntries) {
        canvas->addString(wordEntry.getPosition() + ascender, wordEntry.getWord());
    }
}

bool ATextArea::isPasswordField() const noexcept {
    return false;
}

ATextInputType ATextArea::textInputType() const noexcept {
    return ATextInputType::MULTILINE;
}
