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

#include "AAbsoluteLayout.h"

void AAbsoluteLayout::layout(int x, int y, int width, int height) {
    for (const auto& i : mViews) {
        if (auto offset = i.view->absoluteOffset()) {
            const int dx = offset->x.getValuePx();
            const int dy = offset->y.getValuePx();
            const auto available = glm::max(glm::ivec2(width - dx, height - dy), glm::ivec2(0));
            const auto size = i.view->measure({
                .minInline = i.view->getExpandingHorizontal() ? available.x : 0,
                .maxInline = available.x,
                .minBlock = i.view->getExpandingVertical() ? available.y : 0,
                .maxBlock = available.y,
            });
            i.view->layout(x + dx, y + dy, size.x, size.y);
            continue;
        }
        if (i.pivotX && i.pivotY) {
            const int measuredHeight =
                i.sizeY ? static_cast<int>(i.sizeY->getValuePx()) : i.view->measure(AConstraints {}).y;
            i.view->layout(
                i.pivotX->getValuePx() + x, i.pivotY->getValuePx() + y,
                i.sizeX ? i.sizeX->getValuePx() : i.view->computeMinMaxAxis().max,
                measuredHeight);
            continue;
        }
        i.view->layout(i.view->getPosition(), i.view->getSize());
    }
}

glm::ivec2 AAbsoluteLayout::onIntrinsicMeasure(AConstraints constraints) {
    glm::ivec2 size = {};
    for (const auto& i : mViews) {
        if (auto offset = i.view->absoluteOffset()) {
            const int dx = offset->x.getValuePx();
            const int dy = offset->y.getValuePx();
            const auto measured = i.view->measure({
                .maxInline = constraints.isUnlimitedInline() ? -1 : std::max(0, constraints.maxInline - dx),
                .maxBlock = constraints.isUnlimitedBlock() ? -1 : std::max(0, constraints.maxBlock - dy),
            });
            size = glm::max(size, glm::ivec2(dx, dy) + measured);
            continue;
        }
        if (!i.pivotX || !i.pivotY) {
            // positioned manually (see layout()); doesn't contribute to our size, as before the layout rework.
            continue;
        }
        const int x = i.pivotX.valueOr(AMetric(0)).getValuePx();
        const int y = i.pivotY.valueOr(AMetric(0)).getValuePx();
        const auto measured = i.view->measure({
            .minInline = 0,
            .maxInline = i.sizeX ? static_cast<int>(i.sizeX->getValuePx()) : constraints.maxInline,
            .minBlock = 0,
            .maxBlock = i.sizeY ? static_cast<int>(i.sizeY->getValuePx()) : constraints.maxBlock,
        });
        size.x = glm::max(size.x, x + (i.sizeX ? static_cast<int>(i.sizeX->getValuePx()) : measured.x));
        size.y = glm::max(size.y, y + (i.sizeY ? static_cast<int>(i.sizeY->getValuePx()) : measured.y));
    }
    return size;
}

AMinMaxAxis AAbsoluteLayout::onComputeIntrinsicMinMaxAxis(int) {
    AMinMaxAxis result;
    for (const auto& i : mViews) {
        if (auto offset = i.view->absoluteOffset()) {
            const int dx = offset->x.getValuePx();
            const auto axis = i.view->computeMinMaxAxis();
            result.min = std::max(result.min, dx + axis.min);
            result.max = std::max(result.max, dx + axis.max);
            continue;
        }
        if (!i.pivotX || !i.pivotY) {
            continue;
        }
        const auto minMax = i.view->computeMinMaxAxis();
        const int x = i.pivotX.valueOr(AMetric(0)).getValuePx();
        result.min = glm::max(result.min, x + (i.sizeX ? static_cast<int>(i.sizeX->getValuePx()) : minMax.min));
        result.max = glm::max(result.max, x + (i.sizeX ? static_cast<int>(i.sizeX->getValuePx()) : minMax.max));
    }
    return result;
}

void AAbsoluteLayout::add(aui::detail::AbsoluteLayoutCell cell) {
    mViews << std::move(cell);
    requestLayout();
}

void AAbsoluteLayout::addView(const _<AView>& view, AOptional<size_t> index) {
    addViewBasicImpl({
        .view = view
    }, index);
}
