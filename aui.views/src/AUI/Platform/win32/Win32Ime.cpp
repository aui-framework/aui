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

#include "Win32Ime.h"
#include <AUI/Common/AVector.h>
#include <imm.h>
#include <algorithm>
#include <string>

namespace {

constexpr LPARAM PREEDIT_CHANGES = GCS_COMPSTR | GCS_COMPATTR | GCS_COMPCLAUSE | GCS_CURSORPOS | GCS_DELTASTART;
constexpr LPARAM COMPOSITION_CHANGES = PREEDIT_CHANGES | GCS_COMPREADSTR | GCS_COMPREADATTR | GCS_COMPREADCLAUSE |
                                      GCS_RESULTSTR | GCS_RESULTCLAUSE | GCS_RESULTREADSTR | GCS_RESULTREADCLAUSE;

/**
 * @brief Input context of a window, released with it (ImmGetContext/ImmReleaseContext).
 */
class InputContext {
public:
    explicit InputContext(HWND window) : mWindow(window), mContext(ImmGetContext(window)) {}
    ~InputContext() {
        if (mContext) {
            ImmReleaseContext(mWindow, mContext);
        }
    }
    InputContext(const InputContext&) = delete;
    InputContext& operator=(const InputContext&) = delete;

    explicit operator bool() const noexcept { return mContext != nullptr; }
    HIMC get() const noexcept { return mContext; }

private:
    HWND mWindow;
    HIMC mContext;
};

std::u16string compositionString(HIMC context, DWORD index) {
    const LONG bytes = ImmGetCompositionStringW(context, index, nullptr, 0);
    if (bytes <= 0) {
        return {};
    }
    std::u16string text(size_t(bytes) / sizeof(char16_t), u'\0');
    ImmGetCompositionStringW(context, index, text.data(), DWORD(bytes));
    return text;
}

/**
 * @return UTF-16 range of the clause being converted, empty when none is.
 */
std::pair<size_t, size_t> targetClause(HIMC context) {
    const LONG count = ImmGetCompositionStringW(context, GCS_COMPATTR, nullptr, 0);
    if (count <= 0) {
        return {};
    }
    AVector<BYTE> attributes(static_cast<size_t>(count));
    ImmGetCompositionStringW(context, GCS_COMPATTR, attributes.data(), DWORD(count));
    const auto isTarget = [](BYTE attribute) {
        return attribute == ATTR_TARGET_CONVERTED || attribute == ATTR_TARGET_NOTCONVERTED;
    };
    const auto first = std::find_if(attributes.begin(), attributes.end(), isTarget);
    const auto last = std::find_if_not(first, attributes.end(), isTarget);
    return { size_t(first - attributes.begin()), size_t(last - attributes.begin()) };
}

class ImmServer final : public AImeConnection::IServer {
public:
    explicit ImmServer(HWND window) : mWindow(window) {}

    void cancel() override {
        if (InputContext context(mWindow); context) {
            ImmNotifyIME(context.get(), NI_COMPOSITIONSTR, CPS_CANCEL, 0);
        }
    }

    // cancel() has already ended the composition, and the window keeps its input context.
    void focusOut() override {}

    void updateCaret(ARect<int> rect) override {
        InputContext context(mWindow);
        if (!context) {
            return;
        }
        COMPOSITIONFORM composition {
            .dwStyle = CFS_POINT,
            .ptCurrentPos = { rect.p1.x, rect.p1.y },
        };
        ImmSetCompositionWindow(context.get(), &composition);
        // Candidates go below the caret and must not cover it.
        CANDIDATEFORM candidate {
            .dwIndex = 0,
            .dwStyle = CFS_EXCLUDE,
            .ptCurrentPos = { rect.p1.x, rect.p2.y },
            .rcArea = { rect.p1.x, rect.p1.y, rect.p2.x, rect.p2.y },
        };
        ImmSetCandidateWindow(context.get(), &candidate);
    }

private:
    HWND mWindow;
};

}   // namespace

_unique<AImeConnection::IServer> aui::win32::ime::createServer(HWND window) {
    return std::make_unique<ImmServer>(window);
}

void aui::win32::ime::handleComposition(HWND window, AImeConnection& connection, LPARAM changes) {
    InputContext context(window);
    if (!context) {
        return;
    }
    if (changes & GCS_RESULTSTR) {
        if (auto result = compositionString(context.get(), GCS_RESULTSTR); !result.empty()) {
            connection.commit(AString(result));
        }
    }
    if (changes & PREEDIT_CHANGES) {
        // The flags tell us which fields changed. Read the full state to preserve the other fields.
        const auto text = compositionString(context.get(), GCS_COMPSTR);
        const LONG nativeCursor = ImmGetCompositionStringW(context.get(), GCS_CURSORPOS, nullptr, 0);
        const size_t cursor = nativeCursor >= 0 ? size_t(nativeCursor) : text.size();
        const auto [targetBegin, targetEnd] = targetClause(context.get());
        connection.preedit(AImeConnection::preeditFromUtf16(text, cursor, targetBegin, targetEnd));
        return;
    }
    if (!(changes & COMPOSITION_CHANGES)) {
        connection.preedit({});
    }
}
