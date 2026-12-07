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

#include <gtest/gtest.h>

#include "AUI/Platform/AMessageBox.h"
#include "AUI/Remote/Agent/Methods.h"

using namespace aui::remote;
using namespace AMessageBox;

namespace {

class MessageBoxJournalTest : public testing::Test {
protected:
    MessageBoxJournalTest() { registerMessageBoxMethods(mDispatcher, mJournal); }

    /// The methods are synchronous: the response is ready when handle() returns.
    AJson rpc(const AString& method, AJson params = AJson::Object {}) {
        AString response;
        mDispatcher.handle(AJson::toString(AJson {
                             { "jsonrpc", "2.0" },
                             { "id", 1 },
                             { "method", method },
                             { "params", std::move(params) },
                           }),
                           [&](AString r) { response = std::move(r); });
        EXPECT_FALSE(response.empty()) << "no response to " << method;
        return AJson::fromString(response.empty() ? AString("{}") : response);
    }

    MessageBoxJournal mJournal;
    JsonRpcDispatcher mDispatcher;
};

}   // namespace

TEST_F(MessageBoxJournalTest, AnswersWithoutShowingAndRecords) {
    mJournal.intercept();
    EXPECT_EQ(show(nullptr, "Title", "Text", Icon::WARNING, Button::OK), ResultButton::OK);
    EXPECT_EQ(show(nullptr, "Delete?", "Really", Icon::NONE, Button::YES_NO), ResultButton::NO);
    EXPECT_EQ(show(nullptr, "Save?", "Changes", Icon::NONE, Button::YES_NO_CANCEL), ResultButton::CANCEL);

    auto list = rpc("messageBox.list")["result"];
    EXPECT_EQ(list["policy"].asString(), "answer");
    const auto& boxes = list["boxes"].asArray();
    ASSERT_EQ(boxes.size(), 3u);
    EXPECT_EQ(boxes[0]["title"].asString(), "Title");
    EXPECT_EQ(boxes[0]["message"].asString(), "Text");
    EXPECT_EQ(boxes[0]["icon"].asString(), "warning");
    EXPECT_EQ(boxes[1]["buttons"].asString(), "yes-no");
    EXPECT_EQ(boxes[1]["answer"].asString(), "no");

    const auto since = boxes[2]["seq"].asLongInt() + 1;
    EXPECT_EQ(rpc("messageBox.list", AJson { { "since", since } })["result"]["boxes"].asArray().size(), 0u);
}

TEST_F(MessageBoxJournalTest, QueuedAnswerGoesToTheBoxThatOffersIt) {
    mJournal.intercept();
    rpc("messageBox.answer", AJson { { "answer", "yes" } });
    // OK only: "yes" is not offered and waits for the next box
    EXPECT_EQ(show(nullptr, "Info", "", Icon::NONE, Button::OK), ResultButton::OK);
    EXPECT_EQ(show(nullptr, "Delete?", "", Icon::NONE, Button::YES_NO), ResultButton::YES);
    EXPECT_EQ(show(nullptr, "Delete?", "", Icon::NONE, Button::YES_NO), ResultButton::NO);

    rpc("messageBox.answer", AJson { { "answer", "ok" } });
    rpc("messageBox.answer", AJson { { "clear", true } });
    EXPECT_EQ(rpc("messageBox.list")["result"]["queued"].asArray().size(), 0u);
}

TEST_F(MessageBoxJournalTest, BadAnswerIsAnError) {
    EXPECT_TRUE(rpc("messageBox.answer", AJson { { "answer", "maybe" } }).contains("error"));
}

TEST_F(MessageBoxJournalTest, DestructionBringsTheNativeBoxBack) {
    {
        MessageBoxJournal journal;
        journal.intercept();
    }
    // the native box would block the test: check the handler slot instead
    auto previous = setHandler(nullptr);
    EXPECT_FALSE(previous);
}
