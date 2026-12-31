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

#include "Methods.h"

#include "AUI/Logging/ALogger.h"

namespace aui::remote {

namespace {

static const ALogCategory LOG_TAG { "ARemoteDebug" };
constexpr std::size_t JOURNAL_CAPACITY = 100;

using namespace AMessageBox;

const char* iconName(Icon icon) {
    switch (icon) {
        case Icon::INFO: return "info";
        case Icon::WARNING: return "warning";
        case Icon::CRITICAL: return "critical";
        default: return "none";
    }
}

const char* buttonsName(Button buttons) {
    switch (buttons) {
        case Button::OK_CANCEL: return "ok-cancel";
        case Button::YES_NO: return "yes-no";
        case Button::YES_NO_CANCEL: return "yes-no-cancel";
        default: return "ok";
    }
}

const char* answerName(ResultButton answer) {
    switch (answer) {
        case ResultButton::OK: return "ok";
        case ResultButton::CANCEL: return "cancel";
        case ResultButton::YES: return "yes";
        case ResultButton::NO: return "no";
        default: return "invalid";
    }
}

AOptional<ResultButton> answerFromName(const AString& name) {
    if (name == "ok") return ResultButton::OK;
    if (name == "cancel") return ResultButton::CANCEL;
    if (name == "yes") return ResultButton::YES;
    if (name == "no") return ResultButton::NO;
    return std::nullopt;
}

bool offers(Button buttons, ResultButton answer) {
    switch (buttons) {
        case Button::OK: return answer == ResultButton::OK;
        case Button::OK_CANCEL: return answer == ResultButton::OK || answer == ResultButton::CANCEL;
        case Button::YES_NO: return answer == ResultButton::YES || answer == ResultButton::NO;
        case Button::YES_NO_CANCEL:
            return answer == ResultButton::YES || answer == ResultButton::NO || answer == ResultButton::CANCEL;
    }
    return false;
}

/// The answer that changes the least.
ResultButton defaultAnswer(Button buttons) {
    switch (buttons) {
        case Button::OK: return ResultButton::OK;
        case Button::YES_NO: return ResultButton::NO;
        default: return ResultButton::CANCEL;
    }
}

}   // namespace

MessageBoxJournal::~MessageBoxJournal() {
    if (mIntercepting) {
        AMessageBox::setHandler(nullptr);
    }
}

void MessageBoxJournal::intercept() {
    mIntercepting = true;
    AMessageBox::setHandler([this](const Request& request) { return answer(request); });
}

ResultButton MessageBoxJournal::answer(const Request& request) {
    ResultButton result;
    {
        std::lock_guard lock(mMutex);
        if (!mQueue.empty() && offers(request.buttons, mQueue.front())) {
            result = mQueue.front();
            mQueue.pop_front();
        } else {
            // a queued answer that this box does not offer stays for the next box
            result = defaultAnswer(request.buttons);
        }
        mBoxes.push_back(Stored { mNext++, request, result });
        mBoxes.back().request.parent = nullptr;   // the window may be gone by the time the client asks
        if (mBoxes.size() > JOURNAL_CAPACITY) {
            mBoxes.pop_front();
        }
    }
    aui::logger().warn(LOG_TAG) << "Message box answered with " << answerName(result) << " instead of the user: \""
                           << request.title << "\": " << request.message;
    return result;
}

std::size_t MessageBoxJournal::enqueue(ResultButton answer) {
    std::lock_guard lock(mMutex);
    mQueue.push_back(answer);
    return mQueue.size();
}

void MessageBoxJournal::clearQueue() {
    std::lock_guard lock(mMutex);
    mQueue.clear();
}

AJson MessageBoxJournal::query(std::uint64_t since) const {
    std::lock_guard lock(mMutex);
    aui::impl::JsonArray boxes;
    for (const auto& box : mBoxes) {
        if (box.seq < since) {
            continue;
        }
        boxes.push_back(AJson {
          { "seq", static_cast<std::int64_t>(box.seq) },
          { "title", box.request.title },
          { "message", box.request.message },
          { "icon", iconName(box.request.icon) },
          { "buttons", buttonsName(box.request.buttons) },
          { "answer", answerName(box.answer) },
        });
    }
    aui::impl::JsonArray queued;
    for (auto answer : mQueue) {
        queued.push_back(AJson(answerName(answer)));
    }
    return AJson {
        { "policy", mIntercepting ? "answer" : "native" },
        { "queued", AJson(std::move(queued)) },
        { "boxes", AJson(std::move(boxes)) },
        { "next", static_cast<std::int64_t>(mNext) },
    };
}

void registerMessageBoxMethods(JsonRpcDispatcher& dispatcher, MessageBoxJournal& journal) {
    // Both run on the network thread: they must work while the UI thread is busy.

    // params: since? (seq)
    dispatcher.registerMethod("messageBox.list", JsonRpcDispatcher::SyncHandler([&journal](const AJson& params) {
        const std::uint64_t since = params.isObject() && params.containsOpt("since")
                                        ? static_cast<std::uint64_t>(params["since"].asLongInt())
                                        : 0;
        return journal.query(since);
    }));

    // params: answer (ok|cancel|yes|no) to queue for the next message box, or clear: true
    dispatcher.registerMethod("messageBox.answer", JsonRpcDispatcher::SyncHandler([&journal](const AJson& params) {
        if (!params.isObject()) {
            throw RpcException(rpc_code::INVALID_PARAMS, "missing param: answer", "ok, cancel, yes or no");
        }
        if (auto clear = params.containsOpt("clear"); clear && clear->asBool()) {
            journal.clearQueue();
        }
        if (auto name = params.containsOpt("answer")) {
            auto answer = answerFromName(name->asString());
            if (!answer) {
                throw RpcException(rpc_code::INVALID_PARAMS, "unknown answer: " + name->asString(),
                                   "ok, cancel, yes or no");
            }
            journal.enqueue(*answer);
        }
        if (!journal.intercepting()) {
            aui::logger().warn(LOG_TAG) << "messageBox.answer: message boxes are native (AUI_REMOTE_MESSAGE_BOXES or "
                                      "ARemoteDebug::Options::messageBoxes), the answer waits unused";
        }
        return journal.query(UINT64_MAX);
    }));
}

}   // namespace aui::remote
