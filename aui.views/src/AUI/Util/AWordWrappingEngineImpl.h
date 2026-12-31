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

#include <range/v3/all.hpp>
#include "AWordWrappingEngine.h"

template<typename Container>
void AWordWrappingEngine<Container>::performLayout(const glm::ivec2& offset, const glm::ivec2& size, bool writePositions) {
    if (mEntries.empty()) {
        mHeight = 0;
        mWidth = 0;
        return;
    }

    // Horizontally, everything is in fractions of a pixel (see Entry). Rows go down by whole pixels, as before.

    // the sums of the same advances may differ in the last bits depending on the order they were added in
    static constexpr float FIT_TOLERANCE = 1e-3f;

    struct StandardEntry {
        aui::no_escape<Entry> entry;
        float occupiedHorizontalSpace;
    };

    static constexpr auto UNDEFINED_POSITION_MARKER = std::numeric_limits<float>::lowest();
    struct FloatingEntry {
        aui::no_escape<Entry> entry;
        float occupiedHorizontalSpace;
        int remainingHeight;
        glm::vec2 position;
        bool writePositions = true;

        void setPosition(glm::vec2 p) {
            position = p;
            if (!writePositions || p.x == UNDEFINED_POSITION_MARKER || p.y == UNDEFINED_POSITION_MARKER) {
                return;
            }
            entry->setPosition(p);
        }
    };

    AVector<AVector<StandardEntry>> inflatedEntriesByRows;
    typename decltype(inflatedEntriesByRows)::iterator currentRow;
    float currentRowWidth = 0;
    int currentRowHeight = 0;
    int currentY = offset.y;

    AVector<FloatingEntry> leftFloat;
    AVector<FloatingEntry> rightFloat;

    float maxRowWidth = 0;

    bool firstItem;

    auto sumOfFloating = [](const AVector<FloatingEntry>& floating) {
        float result = 0;
        for (const auto& i : floating) result += i.occupiedHorizontalSpace;
        return result;
    };

    // contents of the row, with a trailing whitespace excluded - the same figure CENTER and RIGHT align by.
    auto rowContentWidth = [&] {
        float result = 0;
        if (!currentRow->empty()) {
            const auto end = currentRow->last().entry->escapesEdges() ? currentRow->end() - 1 : currentRow->end();
            for (auto it = currentRow->begin(); it != end; ++it) result += it->occupiedHorizontalSpace;
        }
        return result;
    };

    auto beginRow = [&] {
        firstItem = true;
        currentRowWidth = sumOfFloating(leftFloat) + sumOfFloating(rightFloat);
        inflatedEntriesByRows.push_back({});
        currentRow = inflatedEntriesByRows.end() - 1;
    };

    auto flushRow = [&](bool last) {
        const float leftPadding = sumOfFloating(leftFloat);
        const float rightPadding = sumOfFloating(rightFloat);
        maxRowWidth = glm::max(maxRowWidth, leftPadding + rightPadding + rowContentWidth());
        const int currentYWithLineHeightApplied = currentY + (mLineHeight - 1.f) / 2.f * currentRowHeight;
        for (AVector<FloatingEntry>* floating : {&leftFloat, &rightFloat}) {
            for (FloatingEntry& i: *floating | ranges::views::reverse) {
                if (i.position.y != UNDEFINED_POSITION_MARKER) {
                    break;
                }
                i.position.y = float(currentYWithLineHeightApplied);
                i.setPosition(i.position);
            }
        }

        auto place = [&](float startX, float spacing) {
            float currentX = startX;
            int index = 0;
            for (auto& i : *currentRow) {
                if (writePositions) {
                    i.entry->setPosition({ currentX + spacing * float(index), float(currentYWithLineHeightApplied) });
                }
                currentX += i.occupiedHorizontalSpace;
                ++index;
            }
        };

        switch (mTextAlign) {
            case ATextAlign::JUSTIFY: {
                if (!last) {
                    const float freeSpace = float(size.x) - leftPadding - rightPadding;
                    const float spacing =
                        (freeSpace - rowContentWidth()) / float(glm::max(int(currentRow->size()) - 1, 1));
                    place(float(offset.x) + leftPadding, spacing);
                    break;
                }
                [[fallthrough]];
            }
            case ATextAlign::LEFT:
                place(float(offset.x) + leftPadding, 0);
                break;

            case ATextAlign::CENTER:
                place(float(offset.x) + leftPadding +
                          (float(size.x) - leftPadding - rightPadding - rowContentWidth()) / 2.f,
                      0);
                break;

            case ATextAlign::RIGHT: {
                float actualRowWidth = rightPadding;
                for (auto& i : *currentRow) actualRowWidth += i.occupiedHorizontalSpace;
                place(float(offset.x + size.x) - actualRowWidth, 0);
                break;
            }
        }
    };

    auto removeRedundantItems = [&currentRowHeight](AVector<FloatingEntry>& fl) {
        for (auto it = fl.begin(); it != fl.end();) {
            it->remainingHeight -= currentRowHeight;
            if (it->remainingHeight <= 0) {
                it = fl.erase(it);
            } else {
                ++it;
            }
        }
    };

    auto nextRow = [&] {
        flushRow(false);
        removeRedundantItems(leftFloat);
        removeRedundantItems(rightFloat);
        currentY += int(float(currentRowHeight) * mLineHeight);
        currentRowHeight = 0;
        beginRow();
    };

    beginRow();

    for (auto currentItem = mEntries.begin(); currentItem != mEntries.end(); ++currentItem) {
        auto currentItemSize = (*currentItem)->getSize();
        const int currentItemHeight = int(glm::ceil(currentItemSize.y));
        bool forcesNextLine = (*currentItem)->forcesNextLine();
        bool escapesEdges = (*currentItem)->escapesEdges();

        // check if entry fits into the row
        if (currentRowWidth + currentItemSize.x > float(size.x) + FIT_TOLERANCE && !escapesEdges &&
            !currentRow->empty()) {
            nextRow();
        }
        if (firstItem) {
            if (mTextAlign == ATextAlign::JUSTIFY && (*currentItem)->escapesEdges()) {
                currentItemSize.x = 0;
            }
            firstItem = false;
        }
        switch ((*currentItem)->getFloat()) {
            case AFloat::LEFT: {
                const float position = sumOfFloating(leftFloat);
                leftFloat.push_back({*currentItem, currentItemSize.x, currentItemHeight, {}, writePositions});
                leftFloat.last().setPosition({position, UNDEFINED_POSITION_MARKER });
                break;
            }

            case AFloat::RIGHT: {
                rightFloat.push_back({*currentItem, currentItemSize.x, currentItemHeight, {}, writePositions});
                const float position = float(offset.x + size.x) - sumOfFloating(rightFloat);
                rightFloat.last().setPosition({position, UNDEFINED_POSITION_MARKER });
                break;
            }

            case AFloat::NONE:
                currentRow->push_back({*currentItem, currentItemSize.x});
                currentRowHeight = glm::max(currentRowHeight, currentItemHeight);
                break;
        }

        currentRowWidth += currentItemSize.x;

        if (forcesNextLine) {
            nextRow();
        }
    }
    flushRow(true);

    auto floatingMax = [&] {
        auto r = ranges::views::concat(leftFloat, rightFloat);
        if (r.empty()) {
            return 0;
        }
        return ranges::max(r | ranges::views::transform([](const FloatingEntry& e) {
            return int(e.position.y) + e.remainingHeight;
        }));
    }();

    mHeight = std::max(currentY + int(float(currentRowHeight) * mLineHeight), floatingMax) - offset.y;
    mWidth = int(glm::ceil(maxRowWidth - FIT_TOLERANCE));
}
