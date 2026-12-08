/*
 * SPDX-License-Identifier: MPL-2.0
 */
#include "AImeConnection.h"
#include <AUI/Util/ARaiiHelper.h>

AImeConnection::IClient::~IClient() {
    if (auto connection = mConnection.lock()) {
        connection->finish();
    }
}

_<AImeConnection> AImeConnection::create(const _<IClient>& client) {
    AUI_ASSERTX(client != nullptr, "AImeConnection requires an input-method client");
    AUI_ASSERTX(client->mConnection.expired(), "An editor cannot have two active IME connections");
    auto connection = aui::ptr::manage_shared(new AImeConnection(client));
    client->mConnection = connection;
    return connection;
}

AImeConnection::AImeConnection(const _<IClient>& client) : mClient(client) {}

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

void AImeConnection::preedit(Preedit preedit) {
    auto target = client();
    if (mState != State::ACTIVE || !target || !target->imeIsEditable()) {
        return;
    }
    target->imePreedit(std::move(preedit));
    // Native input methods need the new position in this transaction, not after the next paint.
    updateCaret();
}

bool AImeConnection::commit(AString text) {
    auto target = client();
    if (!target || !target->imeIsEditable()) {
        return false;
    }
    const bool accepted = target->imeCommit(std::move(text));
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
