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
#include <AUI/Common/AByteBuffer.h>
#include <AUI/Url/AUrl.h>
#include <AUI/IO/AStringStream.h>
#include <AUI/Thread/AFuture.h>

TEST(Url, LocalUnix1) {
    EXPECT_EQ(AUrl("/home/test/file.txt").full(), "file:///home/test/file.txt");
}

TEST(Url, LocalUnix2) {
    EXPECT_EQ(AUrl("./file.txt").full(), "file://file.txt");
}

TEST(Url, LocalWindows) {
    EXPECT_EQ(AUrl("C:/Users/test/file.txt").full(), "file://C:/Users/test/file.txt");
}

TEST(Url, Http) {
    AUrl url("https://github.com/aui-framework/aui");
    EXPECT_EQ(url.full(), "https://github.com/aui-framework/aui");
    EXPECT_EQ(url.schema(), "https");
    EXPECT_EQ(url.path(), "github.com/aui-framework/aui");
}

TEST(Url, Builtin) {
    AUrl url(":asset/test.txt");
    EXPECT_EQ(url.full(), "builtin://asset/test.txt");
    EXPECT_EQ(url.schema(), "builtin");
    EXPECT_EQ(url.path(), "asset/test.txt");
}

TEST(Url, AsyncResolver) {
    using Future = AFuture<_<IInputStream>>;
    auto pending = _new<AOptional<Future::Resolver>>();
    AUrl::registerAsyncResolver("url-test-async", [pending](AUrl url) {
        EXPECT_EQ(url.path(), "test");
        return Future::create([&](Future::Resolver resolver) { *pending = std::move(resolver); });
    });

    auto future = AUrl("url-test-async://test").openAsync();
    EXPECT_FALSE(future.hasResult());
    ASSERT_TRUE(*pending);
    (*pending)->supplyValue(_new<AStringStream>(std::string("hello")));
    pending->reset();
    EXPECT_EQ(AByteBuffer::fromStream(**future), AByteBuffer::fromString("hello"));
}

TEST(Url, AsyncFallsBackToSyncResolver) {
    AUrl::registerResolver("url-test-fallback", [](const AUrl& url) {
        return std::make_unique<AStringStream>(url.path());
    });
    AUrl::registerAsyncResolver("url-test-fallback", [](AUrl) {
        return AFuture<_<IInputStream>>::fromValue(nullptr);
    });

    auto stream = AUrl("url-test-fallback://test").openAsync().get();
    EXPECT_EQ(AByteBuffer::fromStream(*stream), AByteBuffer::fromString("test"));
}

TEST(Url, CancellingOpenCancelsResolver) {
    using Future = AFuture<_<IInputStream>>;
    auto pending = _new<AOptional<Future::Resolver>>();
    AUrl::registerAsyncResolver("url-test-cancel", [pending](AUrl) {
        return Future::create([&](Future::Resolver resolver) { *pending = std::move(resolver); });
    });

    {
        auto future = AUrl("url-test-cancel://test").openAsync();
        ASSERT_TRUE(*pending);
        EXPECT_FALSE((*pending)->isCancelled());
    }
    EXPECT_TRUE((*pending)->isCancelled());
    pending->reset();
}
