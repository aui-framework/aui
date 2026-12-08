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

#include "ACanvasRecording.h"
#include "IRendererText.hpp"
#include "ACanvas.hpp"

#include <atomic>

namespace {
std::atomic<bool> gEnabled = false;
}

void aui::setCanvasRecordingEnabled(bool enabled) noexcept { gEnabled = enabled; }

bool aui::isCanvasRecordingEnabled() noexcept { return gEnabled; }

bool aui::IPrerenderedString::drawToRecorder(ACanvas& canvas) {
    if (!mSource) {
        return false;
    }
    auto recorder = dynamic_cast<ICanvasRecorder*>(&canvas);
    if (!recorder) {
        return false;
    }
    recorder->prerenderedText(*mSource);
    return true;
}

void aui::IMultiStringCanvas::rememberRun(const glm::ivec2& position, std::u32string_view text) {
    if (isCanvasRecordingEnabled()) {
        mRuns.push_back({ position, std::u32string(text) });
    }
}

void aui::IMultiStringCanvas::attachSource(IPrerenderedString& string, const AFontStyle& style) {
    if (!mRuns.empty()) {
        string.mSource = _new<TextSource>(TextSource { .style = style, .runs = std::move(mRuns) });
        mRuns.clear();
    }
}
