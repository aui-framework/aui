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

#include <deque>
#include <functional>
#include <mutex>

#include "AUI/Platform/AMessageBox.h"
#include "JsonRpc.h"
#include "RefTable.h"

namespace aui::remote {

/**
 * @brief Looks up a window by the optional `windowId` param; without it, the first window that is not a popup.
 * @throws RpcException with NO_SUCH_WINDOW or STALE_REF
 */
_<AWindow> windowFromParams(const AJson& params, RefTable& refs);

/**
 * @brief The implementation of `view.find`; must be called on the UI thread.
 * @return array of described views
 */
AJson findViews(RefTable& refs, const AJson& params);

/**
 * `window.list`, `view.tree`, `view.find`, `view.properties`, `view.hitTest`, `view.interactive`.
 */
void registerInspectionMethods(JsonRpcDispatcher& dispatcher, RefTable& refs);

/**
 * `animation.clock`, `window.resize`, `window.setScale`, `view.scrollIntoView`.
 */
void registerWindowMethods(JsonRpcDispatcher& dispatcher, RefTable& refs);

/**
 * `screenshot`.
 */
void registerScreenshotMethods(JsonRpcDispatcher& dispatcher, RefTable& refs);

/**
 * @brief The pointer `input.pointer` uses when the client does not choose one: `finger` on mobile platforms, `mouse`
 * elsewhere.
 */
AString defaultPointer();

/**
 * `input.pointer`, `input.touch`, `input.gesture`, `input.type`, `input.key`.
 */
void registerInputMethods(JsonRpcDispatcher& dispatcher, RefTable& refs);

/**
 * `wait.idle`, `wait.view`.
 */
void registerWaitMethods(JsonRpcDispatcher& dispatcher, RefTable& refs);

/**
 * `frames.subscribe`, `frames.unsubscribe`, `frames.ack`: the window as a stream of JPEG frames along with the diffs of
 * its view tree, pushed as `frames.frame` notifications. See docs/agentic-development.md.
 */
void registerFrameMethods(JsonRpcDispatcher& dispatcher, RefTable& refs);

/**
 * @brief Functions the application exposes to the client with ARemoteDebug::registerFunction.
 */
class FunctionRegistry {
public:
    using Handler = std::function<AFuture<AJson>(const AJson& arguments)>;

    void add(AString name, AString description, Handler handler);

    struct Entry {
        AString description;
        Handler handler;
    };
    [[nodiscard]] AOptional<Entry> find(const AString& name) const;
    [[nodiscard]] AMap<AString, AString> descriptions() const;

private:
    mutable std::mutex mMutex;
    AMap<AString, Entry> mEntries;
};

/**
 * `fn.list`, `fn.call`.
 */
void registerFunctionMethods(JsonRpcDispatcher& dispatcher, FunctionRegistry& functions);

/**
 * `diag.log`: the recent log entries.
 */
void registerDiagnosticsMethods(JsonRpcDispatcher& dispatcher);

/**
 * @brief Message boxes the agent has answered instead of the user (ARemoteDebug::MessageBoxPolicy::ANSWER).
 */
class API_AUI_DEV_EXTRAS MessageBoxJournal {
public:
    ~MessageBoxJournal();

    /**
     * @brief Makes AMessageBox::show answer through this journal until it is destroyed.
     */
    void intercept();

    [[nodiscard]] bool intercepting() const noexcept { return mIntercepting; }

    /**
     * @brief Answers a message box: the next queued answer or the default one; records it.
     */
    AMessageBox::ResultButton answer(const AMessageBox::Request& request);

    /**
     * @brief Queues the answer to the next message box.
     * @return how many answers are queued.
     */
    std::size_t enqueue(AMessageBox::ResultButton answer);

    void clearQueue();

    /**
     * @brief `{ policy, queued, boxes: [{ seq, title, message, icon, buttons, answer }] }` of the boxes from `since`.
     */
    [[nodiscard]] AJson query(std::uint64_t since) const;

private:
    struct Stored {
        std::uint64_t seq;
        AMessageBox::Request request;
        AMessageBox::ResultButton answer;
    };
    mutable std::mutex mMutex;
    std::deque<Stored> mBoxes;
    std::deque<AMessageBox::ResultButton> mQueue;
    std::uint64_t mNext = 1;
    bool mIntercepting = false;
};

API_AUI_DEV_EXTRAS void registerMessageBoxMethods(JsonRpcDispatcher& dispatcher, MessageBoxJournal& journal);

}   // namespace aui::remote
