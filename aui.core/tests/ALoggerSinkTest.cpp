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
#include <atomic>
#include <thread>

#include <AUI/Common/AByteBuffer.h>
#include <AUI/Common/AException.h>
#include <AUI/Common/AVector.h>
#include <AUI/IO/AFileInputStream.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Thread/AThread.h>
#include <AUI/Util/kAUI.h>

namespace {
struct StreamOnly {
    int value;

    friend std::ostream& operator<<(std::ostream& out, StreamOnly item) { return out << "value=" << item.value; }
};

AString readLog(const APath& path) {
    return AString::fromUtf8(AByteBuffer::fromStream(AFileInputStream(path)));
}
}   // namespace

TEST(ALoggerSink, SeveralSinksReceiveEntries) {
    AVector<AString> first, second;
    ALogger log {
        _new<ALogger::CallbackSink>([&](const ALogger::Entry& e) { first << "{}:{}"_format(e.prefix, e.message); }),
        _new<ALogger::CallbackSink>([&](const ALogger::Entry& e) { second << "{}:{}"_format(e.prefix, e.message); }),
    };
    log.info("SinkTest") << "hello";
    EXPECT_EQ(first, AVector<AString> { "SinkTest:hello" });
    EXPECT_EQ(second, first);
}

TEST(ALoggerSink, FilterAndSinkReceiveTheSameMetadata) {
    std::chrono::system_clock::time_point timestamp;
    const auto thread = AThread::current();
    const auto name = thread ? thread->threadName() : AString("?");
    bool received = false;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        received = true;
        EXPECT_EQ(entry.timestamp, timestamp);
        EXPECT_EQ(entry.threadName, name.view());
    }) };
    log.setFilter([&](const ALogger::Entry& entry) {
        timestamp = entry.timestamp;
        return true;
    });
    log.info("SinkTest") << "hello";
    EXPECT_TRUE(received);
    EXPECT_NE(timestamp, std::chrono::system_clock::time_point {});
}

TEST(ALoggerSink, SinkThresholdControlsBothEnabledCheckAndDelivery) {
    static const ALogCategory TAG { "SinkTest" };
    ALogger log;
    EXPECT_FALSE(log.isEnabled(TAG, ALogger::ERR));
    int calls = 0;
    auto sink = _new<ALogger::CallbackSink>([&](const ALogger::Entry&) { ++calls; });
    log.addSink(sink, ALogger::WARN);
    EXPECT_FALSE(log.isEnabled(TAG, ALogger::INFO));
    EXPECT_TRUE(log.isEnabled(TAG, ALogger::WARN));

    int otherCalls = 0;
    auto other = _new<ALogger::CallbackSink>([&](const ALogger::Entry&) { ++otherCalls; });
    log.addSink(other);
    EXPECT_TRUE(log.isEnabled(TAG, ALogger::INFO));
    log.info(TAG) << "second only";
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(otherCalls, 1);

    log.setSinkLevel(sink, ALogger::INFO);
    log.removeSink(other);
    log.removeSink(other);
    log.info(TAG) << "first only";
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(otherCalls, 1);
    log.setSinkLevel(sink, ALogger::OFF);
    EXPECT_FALSE(log.isEnabled(TAG, ALogger::CRITICAL));
}

TEST(ALoggerSink, TagThresholdIsInclusive) {
    constexpr auto TAG = "ThresholdTest";
    AVector<ALogger::Level> levels;
    ALogger log {
        _new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) { levels << entry.level; }),
    };

    log.setLogLevel(TAG, ALogger::ERR);
    log.trace(TAG) << "hidden";
    log.debug(TAG) << "hidden";
    log.info(TAG) << "hidden";
    log.warn(TAG) << "hidden";
    log.err(TAG) << "error";
    log.critical(TAG) << "critical";

    log.setLogLevel(TAG, ALogger::CRITICAL);
    log.err(TAG) << "hidden";
    log.critical(TAG) << "critical";

    log.setLogLevel(TAG, ALogger::OFF);
    log.critical(TAG) << "hidden";
    EXPECT_EQ(levels, (AVector<ALogger::Level> { ALogger::ERR, ALogger::CRITICAL, ALogger::CRITICAL }));
}

TEST(ALoggerSink, CallbackCanMuteCategoryAndItsChildrenUntilReset) {
    constexpr auto TAG = "ExactTag";
    AVector<AString> messages;
    ALogger log;
    log.addSink(_new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        messages.emplace_back(entry.message);
        if (entry.prefix == TAG) {
            log.setLogLevel(entry.prefix, ALogger::OFF);
        }
    }));

    log.info(TAG) << "first";
    log.info(TAG) << "hidden";
    log.info("ExactTag.Child") << "hidden";
    log.info("exacttag") << "different case";
    log.info("ExactTagSuffix") << "different component";
    log.resetLogLevel(TAG);
    log.info(TAG) << "restored";
    EXPECT_EQ(messages, (AVector<AString> { "first", "different case", "different component", "restored" }));
}

TEST(ALoggerSink, MostSpecificRuleWinsAndLastDuplicateReplacesEarlierRule) {
    static const ALogCategory TAG { "aui.ui.task.worker" };
    ALogger log { _new<ALogger::CallbackSink>([](const ALogger::Entry&) {}) };
    log.configure({
        .level = ALogger::WARN,
        .categories = {
            { "aui.ui.task", ALogger::TRACE },
            { "aui.ui", ALogger::OFF },
            { "aui.ui.task", ALogger::INFO },
        },
    });
    EXPECT_TRUE(log.isEnabled(TAG, ALogger::INFO));
    EXPECT_FALSE(log.isEnabled(TAG.name(), ALogger::DEBUG));
    EXPECT_FALSE(log.isEnabled("aui.ui.queue", ALogger::CRITICAL));
    EXPECT_TRUE(log.isEnabled("aui.uikit", ALogger::WARN));
    EXPECT_FALSE(log.isEnabled("aui.uikit", ALogger::INFO));
    EXPECT_FALSE(log.isEnabled(TAG, ALogger::OFF));
}

TEST(ALoggerSink, TaskRuleCanBeOverriddenWithoutMutingQueueOrLayout) {
    ALogger log { _new<ALogger::CallbackSink>([](const ALogger::Entry&) {}) };
    log.setLogLevel("aui.ui.task", ALogger::OFF);
    EXPECT_FALSE(log.isEnabled("aui.ui.task", ALogger::WARN));
    EXPECT_TRUE(log.isEnabled("aui.ui.queue", ALogger::WARN));
    EXPECT_TRUE(log.isEnabled("aui.ui.layout", ALogger::WARN));

    log.setLogLevel("Performance", ALogger::ERR);
    EXPECT_FALSE(log.isEnabled("aui.ui.render", ALogger::WARN));
    EXPECT_FALSE(log.isEnabled("aui.core.pointers", ALogger::WARN));
    EXPECT_FALSE(log.isEnabled("aui.ui.task", ALogger::ERR));
    log.resetLogLevel("aui.ui.task");
    EXPECT_TRUE(log.isEnabled("aui.ui.task", ALogger::ERR));
}

TEST(ALoggerSink, ConcurrentChangesInvalidateBothCachedCategories) {
    static const ALogCategory FIRST { "ConcurrentThresholdTest.child" };
    static const ALogCategory SECOND { "ConcurrentThresholdTest.child" };
    constexpr auto PARENT = "ConcurrentThresholdTest";
    auto& log = aui::logger();
    log.setLogLevel(PARENT, ALogger::WARN);
    AUI_DEFER { log.resetLogLevel(PARENT); };
    EXPECT_TRUE(FIRST.isEnabled(ALogger::WARN));
    EXPECT_TRUE(SECOND.isEnabled(ALogger::WARN));

    std::thread writer([&] {
        for (int i = 0; i < 1'000; ++i) {
            log.setLogLevel(PARENT, ALogger::WARN);
            log.setLogLevel(PARENT, ALogger::ERR);
        }
    });
    for (int i = 0; i < 1'000; ++i) {
        EXPECT_FALSE(FIRST.isEnabled(ALogger::INFO));
        EXPECT_TRUE(SECOND.isEnabled(ALogger::ERR));
    }
    writer.join();
    EXPECT_FALSE(FIRST.isEnabled(ALogger::WARN));
    EXPECT_FALSE(SECOND.isEnabled(ALogger::WARN));
}

TEST(ALoggerSink, DirectAndLazyCallsRespectTheSameDebugMode) {
    static const ALogCategory TAG { "LazyLogging" };
    auto& log = aui::logger();
    const auto previous = log.isDebug();
    int calls = 0;
    auto sink = _new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        if (entry.prefix == TAG.name()) {
            ++calls;
        }
    });
    log.addSink(sink);
    AUI_DEFER {
        log.removeSink(sink);
        log.resetLogLevel(TAG.name());
        log.setDebugMode(previous);
    };

    int evaluated = 0;
    log.setDebugMode(false);
    EXPECT_FALSE(TAG.isEnabled(ALogger::DEBUG));
    log.debug(TAG) << "hidden";
    log.debug(TAG.name()) << "hidden";
    ALOG_DEBUG(TAG) << ++evaluated;
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(evaluated, 0);

    log.setLogLevel(TAG.name(), ALogger::TRACE);
    log.debug(TAG) << "direct";
    ALOG_DEBUG(TAG) << ++evaluated;
    int tagEvaluations = 0;
    const auto tag = [&] {
        ++tagEvaluations;
        return AString(TAG.name());
    };
    ALOG_TRACE(tag()) << ++evaluated;
    EXPECT_EQ(tagEvaluations, 1);
    EXPECT_EQ(calls, 3);
    EXPECT_EQ(evaluated, 2);

    log.resetLogLevel(TAG.name());
    EXPECT_FALSE(TAG.isEnabled(ALogger::DEBUG));
    log.setDebugMode(true);
    EXPECT_TRUE(TAG.isEnabled(ALogger::DEBUG));
}

TEST(ALoggerSink, CustomSinkAndFlush) {
    struct MySink : ALogger::ISink {
        int logged = 0;
        int flushed = 0;
        void log(const ALogger::Entry&) override { ++logged; }
        void flush() override { ++flushed; }
    };
    auto sink = _new<MySink>();
    ALogger log { sink };
    log.info("SinkTest") << "x";
    log.flush();
    EXPECT_EQ(sink->logged, 1);
    EXPECT_EQ(sink->flushed, 1);
}

TEST(ALoggerSink, LegacyOnLoggedCoexistsWithSinks) {
    int legacy = 0, legacy2 = 0, sinkCalls = 0;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry&) { ++sinkCalls; }) };
    log.onLogged([&](const AString&, const AString&, ALogger::Level) { ++legacy; });
    log.info("SinkTest") << "x";
    log.onLogged([&](const AString&, const AString&, ALogger::Level) { ++legacy2; });
    log.info("SinkTest") << "y";
    log.onLogged(nullptr);
    log.info("SinkTest") << "z";
    EXPECT_EQ(legacy, 1);
    EXPECT_EQ(legacy2, 1);
    EXPECT_EQ(sinkCalls, 3);
}

TEST(ALoggerSink, SinkMayRemoveItself) {
    ALogger log;
    _<ALogger::ISink> sink;
    int calls = 0;
    sink = _new<ALogger::CallbackSink>([&](const ALogger::Entry&) {
        ++calls;
        log.removeSink(sink);
    });
    log.addSink(sink);
    log.info("SinkTest") << "once";
    log.info("SinkTest") << "twice";
    EXPECT_EQ(calls, 1);
}

TEST(ALoggerSink, LoggingFromSeveralThreads) {
    std::atomic<int> calls = 0;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry&) { ++calls; }) };
    AVector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < 50; ++j) {
                log.info("SinkTest") << "message";
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }
    EXPECT_EQ(calls.load(), 200);
}

TEST(ALoggerSink, FailureOfOneSinkDoesNotPreventDeliveryToOthers) {
    AVector<AString> messages;
    ALogger log;
    log.addSink(_new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        if (entry.message == "outer") {
            log.warn("SinkTest") << "recursive";
            throw AException("sink error");
        }
    }));
    log.addSink(_new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        messages.emplace_back(entry.message);
    }));
    log.info("SinkTest") << "outer";
    log.info("SinkTest") << "next";
    EXPECT_EQ(messages, (AVector<AString> { "outer", "next" }));
}

TEST(ALoggerSink, FailedFilterDoesNotLeakTextToSinks) {
    AVector<AString> messages;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        messages.emplace_back(entry.message);
    }) };
    log.setFilter([](const ALogger::Entry&) -> bool { throw AException("filter error"); });
    log.info("SinkTest") << "private";
    log.setFilter([](const ALogger::Entry& entry) { return entry.message != "private"; });
    log.info("SinkTest") << "private";
    log.info("SinkTest") << "public";
    log.setFilter(nullptr);
    log.info("SinkTest") << "after reset";
    EXPECT_EQ(messages, (AVector<AString> { "public", "after reset" }));
}

TEST(ALoggerSink, WriterOwnsTemporaryTagAndRespectsViewBounds) {
    AVector<AString> entries;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry& e) {
        entries << "{}:{}"_format(e.prefix, e.message);
    }) };
    {
        auto writer = log.info("temporary tag longer than short string storage {}"_format(42));
        writer << AStringView("hello-extra", 5) << ' ' << StreamOnly { 7 };
    }
    log.info(AStringView("tag-extra", 3), "n={:03}", 5);
    EXPECT_EQ(entries, (AVector<AString> {
        "temporary tag longer than short string storage 42:hello value=7",
        "tag:n=005",
    }));
}

TEST(ALoggerSink, LongMessageHasNoNullTerminator) {
    const AString text(5'000, 'x');
    AString message;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry& e) { message = e.message; }) };
    log.info("SinkTest") << text;
    EXPECT_EQ(message, text);
}

TEST(ALoggerSink, FileLoggersAreIndependentOfOneAnotherAndOfGlobalCategoryCache) {
    static const ALogCategory TAG { "AuditTest" };
    aui::logger().setLogLevel(TAG.name(), ALogger::OFF);
    AUI_DEFER { aui::logger().resetLogLevel(TAG.name()); };
    EXPECT_FALSE(TAG.isEnabled(ALogger::INFO));

    const APathOwner first(APath::nextRandomTemporary());
    const APathOwner second(APath::nextRandomTemporary());
    {
        ALogger audit { _new<ALogger::FileSink>(first.value()) };
        ALogger other { _new<ALogger::FileSink>(second.value()) };
        EXPECT_TRUE(audit.isEnabled(TAG, ALogger::INFO));
        other.setLogLevel(TAG.name(), ALogger::WARN);
        audit.info(TAG, "account {}", 13);
        other.info(TAG) << "hidden";
        other.warn(TAG) << "other";
        EXPECT_FALSE(TAG.isEnabled(ALogger::INFO));
    }
    {
        ALogger reopened { _new<ALogger::FileSink>(first.value()) };
        reopened.info(TAG) << "appended";
    }
    const auto contents = readLog(first.value());
    EXPECT_TRUE(contents.contains("account 13"));
    EXPECT_TRUE(contents.contains("appended"));
    EXPECT_FALSE(contents.contains("other"));
    const auto otherContents = readLog(second.value());
    EXPECT_FALSE(otherContents.contains("hidden"));
    EXPECT_TRUE(otherContents.contains("other"));
    EXPECT_FALSE(otherContents.contains("account 13"));
}

TEST(ALoggerSink, TruncationIsExplicit) {
    const APathOwner file(APath::nextRandomTemporary());
    {
        ALogger initial { _new<ALogger::FileSink>(file.value()) };
        initial.info("File") << "previous";
    }
    {
        ALogger cleared {
            _new<ALogger::FileSink>(file.value(), ALogger::FileSink::Options { .truncate = true }),
        };
        cleared.info("File") << "fresh";
    }
    const auto truncated = readLog(file.value());
    EXPECT_TRUE(truncated.contains("fresh"));
    EXPECT_FALSE(truncated.contains("previous"));
}

TEST(ALoggerSink, FileAccessReopensInAppendModeAfterFailure) {
    const APathOwner file(APath::nextRandomTemporary());
    {
        ALogger log;
        log.setLogFile(file.value());
        EXPECT_EQ(log.logFile(), file.value());
        log.info("File") << "before access";
        EXPECT_THROW(log.doLogFileAccessSafe([&] {
            EXPECT_TRUE(readLog(file.value()).contains("before access"));
            throw AException("read failed");
        }), AException);
        log.info("File") << "after access";
    }
    const auto text = readLog(file.value());
    EXPECT_TRUE(text.contains("before access"));
    EXPECT_TRUE(text.contains("after access"));
}

TEST(ALoggerSink, WholeSecondsMinutesAndHoursKeepTimestampFormatting) {
    using namespace std::chrono_literals;
    AVector<AString> messages;
    ALogger log { _new<ALogger::CallbackSink>([&](const ALogger::Entry& entry) {
        messages.emplace_back(entry.message);
    }) };
    log.info("Time") << 3600s;
    log.info("Time") << 60min;
    log.info("Time") << 1h;
    const auto expected = "{}"_format(std::chrono::system_clock::time_point(1h));
    EXPECT_EQ(messages, (AVector<AString> { expected, expected, expected }));
}

TEST(ALoggerSink, ShutdownFlushesBufferedEntriesEvenWhenTheSinkOutlivesTheLogger) {
    const APathOwner file(APath::nextRandomTemporary());
    auto sink = _new<ALogger::FileSink>(file.value(), ALogger::FileSink::Options { .flushOn = ALogger::ERR });
    {
        ALogger log { sink };
        log.info("File") << "buffered until shutdown";
    }
    // Windows denies AFileInputStream access while the sink is still open.
    const auto flushedSize = file.value().fileSize();
    sink.reset();
    EXPECT_EQ(flushedSize, file.value().fileSize());
    EXPECT_TRUE(readLog(file.value()).contains("buffered until shutdown"));
}
