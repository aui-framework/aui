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

#include <AUI/Platform/ASurface.h>
#include <AUI/View/AAbstractTypeable.h>
#include <algorithm>
#include <string_view>

namespace aui::detail {
    // Android keeps a composing word. AUI owns the document and receives only the changed suffix.
    inline void replaceDraft(ASurface& surface, std::u32string_view previous, std::u32string_view text) {
        if (previous == text) {
            return;
        }
        const auto focused = surface.getFocusedView();
        const auto common = std::ranges::mismatch(previous, text);
        if (!previous.empty()) {
            auto editor = _cast<AAbstractTypeable>(focused);
            if (!editor) {
                return;
            }
            // A validator or external binding may have rewritten the draft since the last event.
            const auto cursor = editor->selection();
            const auto contents = editor->getText().toUtf32();
            if (!cursor.empty() || cursor.begin > contents.size() ||
                !std::u32string_view(contents).substr(0, cursor.begin).ends_with(previous)) {
                return;
            }
            if (common.in1 != previous.end()) {
                const auto removed = static_cast<unsigned>(previous.end() - common.in1);
                editor->setSelection({ cursor.begin - removed, cursor.begin });
                if (common.in2 == text.end()) {
                    surface.onKeyDown(AInput::BACKSPACE);
                    surface.onKeyUp(AInput::BACKSPACE);
                    return;
                }
            }
        }
        for (auto it = common.in2; it != text.end() && surface.getFocusedView() == focused; ++it) {
            surface.onCharEntered(*it);
        }
    }
}
