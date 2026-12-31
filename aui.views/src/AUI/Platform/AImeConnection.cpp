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

#include "AImeConnection.h"
#include <AUI/View/detail/FramePhase.h>
#include <AUI/Util/ARaiiHelper.h>

AImeConnection::IClient::~IClient() {
    if (auto connection = mConnection.lock()) {
        connection->finish();
    }
}

AImeConnection::Modifiers AImeConnection::Modifiers::held() {
    const auto either = [](AInput::Key left, AInput::Key right) {
        return AInput::isKeyDown(left) || AInput::isKeyDown(right);
    };
    return {
        .control = either(AInput::LCONTROL, AInput::RCONTROL),
        .shift = either(AInput::LSHIFT, AInput::RSHIFT),
        .alt = either(AInput::LALT, AInput::RALT),
        .system = either(AInput::LSYSTEM, AInput::RSYSTEM),
    };
}

_<AImeConnection> AImeConnection::create(const _<IClient>& client) {
    AUI_ASSERTX(client != nullptr, "AImeConnection requires an input-method client");
    AUI_ASSERTX(client->mConnection.expired(), "An editor cannot have two active IME connections");
    auto connection = aui::ptr::manage_shared(new AImeConnection(client));
    client->mConnection = connection;
    return connection;
}

AImeConnection::AImeConnection(const _<IClient>& client) : mClient(client) {}

AImeConnection::Preedit
AImeConnection::preeditFromUtf16(std::u16string_view text, size_t cursor, size_t targetBegin, size_t targetEnd) {
    Preedit preedit;
    preedit.text.reserve(text.size());
    // codePointAt[i]: index of the code point containing UTF-16 unit i; codePointAt[text.size()] is the length.
    AVector<size_t> codePointAt;
    codePointAt.reserve(text.size() + 1);
    for (size_t i = 0; i < text.size(); ++i) {
        const char16_t unit = text[i];
        codePointAt << preedit.text.size();
        if (AChar::isHighSurrogate(unit) && i + 1 < text.size() && AChar::isLowSurrogate(text[i + 1])) {
            codePointAt << preedit.text.size();
            preedit.text.push_back(AChar::fromSurrogatePair(unit, text[i + 1]));
            ++i;
            continue;
        }
        // a lone surrogate becomes U+FFFD
        preedit.text.push_back(AChar(unit));
    }
    codePointAt << preedit.text.size();
    const auto toCodePoints = [&](size_t offset) { return codePointAt[std::min(offset, text.size())]; };

    preedit.cursor = toCodePoints(cursor);
    const auto begin = toCodePoints(std::min(targetBegin, targetEnd));
    const auto end = toCodePoints(std::max(targetBegin, targetEnd));
    const auto length = preedit.text.size();
    if (begin > 0) {
        preedit.spans << Span { 0, begin, Span::Style::UNDERLINE };
    }
    if (end > begin) {
        preedit.spans << Span { begin, end, Span::Style::SELECTED };
    }
    if (length > end) {
        preedit.spans << Span { end, length, Span::Style::UNDERLINE };
    }
    return preedit;
}

AImeConnection::~AImeConnection() { finish(); }

_<AImeConnection::IClient> AImeConnection::client() const noexcept {
    if (mState != State::ACTIVE && mState != State::CLOSING) {
        return nullptr;
    }
    return mClient.lock();
}

void AImeConnection::setServer(_unique<IServer> server) {
    if (mState != State::ACTIVE) {
        return;
    }
    mServer = std::move(server);
    updateCaret();
}

void AImeConnection::preedit(Preedit preedit, AOptional<Selection> replacement) {
    auto target = client();
    if (mState != State::ACTIVE || !target || !target->imeIsEditable()) {
        return;
    }
    target->imePreedit(std::move(preedit), replacement);
    // Native input methods need the new position in this transaction, not after the next paint.
    updateCaret();
}

bool AImeConnection::commit(AString text, AOptional<Selection> replacement) {
    auto target = client();
    if (!target || !target->imeIsEditable()) {
        return false;
    }
    const bool accepted = target->imeCommit(std::move(text), replacement);
    updateCaret();
    return accepted;
}

bool AImeConnection::deleteSurrounding(int offset, unsigned count) {
    auto target = client();
    if (!target || !target->imeIsEditable() || target->imeIsPassword()) {
        return false;
    }
    const bool accepted = target->imeDeleteSurrounding(offset, count);
    updateCaret();
    return accepted;
}

AOptional<AImeConnection::Surrounding> AImeConnection::surrounding() const {
    auto target = client();
    if (!target || target->imeIsPassword()) {
        return std::nullopt;
    }
    return target->imeSurrounding();
}

bool AImeConnection::isPassword() const {
    auto target = client();
    return target && target->imeIsPassword();
}

bool AImeConnection::isEditable() const {
    auto target = client();
    return target && target->imeIsEditable();
}

bool AImeConnection::supportsEmojiPicker() const {
    return mState == State::ACTIVE && isEditable() && mServer && mServer->supportsEmojiPicker();
}

bool AImeConnection::showEmojiPicker() {
    if (!supportsEmojiPicker()) {
        return false;
    }
    cancel();
    // Native reset can synchronously end the connection or change the client's editability.
    if (!supportsEmojiPicker()) {
        return false;
    }
    updateCaret();
    return supportsEmojiPicker() && mServer->showEmojiPicker();
}

void AImeConnection::updateCaret() {
    // A geometry callback can focus an editor mid-layout. prepareFrame retries once geometry is stable.
    if (aui::view::detail::layoutDepth || aui::view::detail::renderingDepth) {
        return;
    }
    auto target = client();
    if (!target || !mServer) {
        return;
    }
    target->imePrepareCaret();
    if (!mServer || client() != target) {
        return;
    }
    const auto rect = target->imeCaretRect();
    if (!mServer || !client() || mLastCaret == rect) {
        return;
    }
    mLastCaret = rect;
    mServer->updateCaret(rect);
}

void AImeConnection::reset() {
    if (mServer) {
        mServer->cancel();
    }
    if (auto target = mClient.lock()) {
        target->imeCancel();
    }
    mLastCaret.reset();
}

void AImeConnection::cancel() {
    if (mState != State::ACTIVE) {
        return;
    }
    mState = State::RESETTING;
    AUI_DEFER {
        if (mState == State::RESETTING || mState == State::CLOSING_RESET) {
            mState = State::ACTIVE;
        }
    };
    reset();
    if (mState == State::CLOSING_RESET) {
        finishAfterReset();
        return;
    }
    mState = State::ACTIVE;
    updateCaret();
}

void AImeConnection::finishAfterReset() {
    mState = State::CLOSING;
    auto server = std::move(mServer);
    auto target = mClient.lock();
    if (target) {
        auto current = target->mConnection.lock();
        if (!current || current.get() == this) {
            target->mConnection.reset();
        }
    }
    AUI_DEFER {
        mState = State::FINISHED;
        mClient.reset();
    };
    // Keep the server alive until synchronous focus-out callbacks have returned.
    if (server) {
        server->focusOut();
    }
}

void AImeConnection::finish() {
    if (mState == State::RESETTING) {
        mState = State::CLOSING_RESET;
        return;
    }
    if (mState != State::ACTIVE) {
        return;
    }
    mState = State::CLOSING_RESET;
    AUI_DEFER {
        if (mState == State::CLOSING_RESET) {
            mState = State::ACTIVE;
        }
    };
    reset();
    finishAfterReset();
}
