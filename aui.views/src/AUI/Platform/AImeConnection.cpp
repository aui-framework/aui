/*
 * SPDX-License-Identifier: MPL-2.0
 */
#include "AImeConnection.h"

AImeConnection::IClient::~IClient() {
    if (mConnection) {
        mConnection->finish();
    }
}

AImeConnection::AImeConnection(const _<AView>& view) : mClient(view) {
    auto* client = dynamic_cast<IClient*>(view.get());
    AUI_ASSERT(client != nullptr);
    AUI_ASSERT(client->mConnection == nullptr);
    client->mConnection = this;
}

AImeConnection::~AImeConnection() { finish(); }

void AImeConnection::setServer(_unique<IServer> server) {
    if (!mActive) {
        return;
    }
    mServer = std::move(server);
    updateCaret();
}

void AImeConnection::preedit(Preedit preedit) {
    auto view = mClient.lock();
    if (!mActive || mResetting || !view) {
        return;
    }
    auto& client = dynamic_cast<IClient&>(*view);
    if (client.imeIsEditable()) {
        client.imePreedit(std::move(preedit));
    }
}

bool AImeConnection::commit(AString text) {
    auto view = mClient.lock();
    if (!mActive || mResetting || !view) {
        return false;
    }
    auto& client = dynamic_cast<IClient&>(*view);
    if (!client.imeIsEditable()) {
        return false;
    }
    const bool accepted = client.imeCommit(std::move(text));
    updateCaret();
    return accepted;
}

bool AImeConnection::deleteSurrounding(int offset, unsigned count) {
    auto view = mClient.lock();
    if (!mActive || mResetting || !view) {
        return false;
    }
    auto& client = dynamic_cast<IClient&>(*view);
    if (!client.imeIsEditable() || client.imeIsPassword()) {
        return false;
    }
    const bool accepted = client.imeDeleteSurrounding(offset, count);
    updateCaret();
    return accepted;
}

AOptional<AImeConnection::Surrounding> AImeConnection::surrounding() const {
    auto view = mClient.lock();
    if (!mActive || !view) {
        return std::nullopt;
    }
    auto& client = dynamic_cast<IClient&>(*view);
    if (client.imeIsPassword()) {
        return std::nullopt;
    }
    return client.imeSurrounding();
}

bool AImeConnection::isPassword() const {
    auto view = mClient.lock();
    return mActive && view && dynamic_cast<IClient&>(*view).imeIsPassword();
}

bool AImeConnection::isEditable() const {
    auto view = mClient.lock();
    return mActive && view && dynamic_cast<IClient&>(*view).imeIsEditable();
}

void AImeConnection::updateCaret() {
    if (!mActive || !mServer) {
        return;
    }
    auto view = mClient.lock();
    if (!view) {
        finish();
        return;
    }
    const auto rect = dynamic_cast<IClient&>(*view).imeCaretRect();
    if (mLastCaret && mLastCaret->p1 == rect.p1 && mLastCaret->p2 == rect.p2) {
        return;
    }
    mLastCaret = rect;
    mServer->updateCaret(rect);
}

void AImeConnection::cancel() {
    if (!mActive || mResetting) {
        return;
    }
    mResetting = true;
    if (mServer) {
        mServer->cancel();
    }
    if (auto view = mClient.lock()) {
        dynamic_cast<IClient&>(*view).imeCancel();
    }
    mResetting = false;
    mLastCaret.reset();
    if (!mClosing) {
        updateCaret();
    }
}

void AImeConnection::finish() {
    if (!mActive || mClosing) {
        return;
    }
    mClosing = true;
    cancel();
    if (mServer) {
        mServer->focusOut();
    }
    mActive = false;
    mServer.reset();
    if (auto view = mClient.lock()) {
        auto& client = dynamic_cast<IClient&>(*view);
        if (client.mConnection == this) {
            client.mConnection = nullptr;
            client.imeCancel();
        }
    }
    mClient.reset();
}
