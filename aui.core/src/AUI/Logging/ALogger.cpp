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

#include "ALogger.h"
#include "AUI/Platform/AProcess.h"
#include <AUI/Common/AMap.h>
#include <cstdio>
#include <ctime>

#if AUI_PLATFORM_ANDROID
#include <android/log.h>
#endif

namespace {
struct TagLevels {
    ASharedMutex mutex;
    AMap<AString, ALogger::Level, std::less<>> levels;
    std::atomic_bool empty = true;
};

TagLevels& tagLevels() {
    static TagLevels instance;
    return instance;
}
}   // namespace

void ALogger::setLogLevel(AStringView tag, Level level) {
    auto& config = tagLevels();
    std::unique_lock lock(config.mutex);
    config.levels[AString(tag)] = level;
    config.empty = false;
}

void ALogger::resetLogLevel(AStringView tag) {
    auto& config = tagLevels();
    std::unique_lock lock(config.mutex);
    config.levels.erase(AString(tag));
    config.empty = config.levels.empty();
}

bool ALogger::isEnabled(AStringView tag, Level level, bool enabledByDefault) {
    if (level == OFF) {
        return false;
    }
    auto& config = tagLevels();
    if (config.empty) {
        return enabledByDefault;
    }
    std::shared_lock lock(config.mutex);
    const auto it = config.levels.find(tag);
    return it == config.levels.end() ? enabledByDefault : level <= it->second;
}

void ALogger::setFilter(Filter filter) {
    auto next = filter ? _new<Filter>(std::move(filter)) : nullptr;
    std::unique_lock lock(mSinks);
    mFilter.swap(next);
}

ALogger::ALogger() {
#ifdef AUI_SHARED_PTR_FIND_INSTANCES
    log(WARN, "Performance")
        << "AUI_SHARED_PTR_FIND_INSTANCES is enabled which dramatically drops performance"
        " since it creates stacktrace on every shared_ptr (_<T>) construction. Use it if"
        " and only if it's actually needed.";
#endif
}

static constexpr AStringView levelName(ALogger::Level level) noexcept {
    switch (level) {
        case ALogger::OFF: return "OFF";
        case ALogger::FATAL: return "FATAL";
        case ALogger::ERR: return "ERR";
        case ALogger::WARN: return "WARN";
        case ALogger::INFO: return "INFO";
        case ALogger::DEBUG: return "DEBUG";
        case ALogger::TRACE: return "TRACE";
    }
    return "UNKNOWN";
}

static ALogger& globalImpl(AOptional<APath> path = std::nullopt) {
#if AUI_PLATFORM_EMSCRIPTEN
    static ALogger l;
#else
    static ALogger l(std::move(
        path.valueOr(APath::getDefaultPath(APath::TEMP).makeDirs() / "aui.{}.log"_format(AProcess::self()->getPid()))));
#endif
    return l;
}

ALogger& ALogger::global() { return globalImpl(); }

void ALogger::setLogFileForGlobal(APath path) { globalImpl(std::move(path)); }

void ALogger::log(Level level, AStringView prefix, AStringView message) {
    const Entry entry { .level = level, .prefix = prefix, .message = message };
    const auto [filter, sinks] = [&] {
        std::unique_lock lock(mSinks);
        return std::pair { mFilter, mSinks.value() };
    }();
    if (filter && !(*filter)(entry)) {
        return;
    }
    for (const auto& sink : sinks) {
        sink->log(entry);
    }

#if AUI_PLATFORM_ANDROID
    const auto priority = [level] {
        switch (level) {
            case OFF: return ANDROID_LOG_SILENT;
            case FATAL: return ANDROID_LOG_FATAL;
            case ERR: return ANDROID_LOG_ERROR;
            case WARN: return ANDROID_LOG_WARN;
            case INFO: return ANDROID_LOG_INFO;
            case DEBUG: return ANDROID_LOG_DEBUG;
            case TRACE: return ANDROID_LOG_VERBOSE;
        }
        return ANDROID_LOG_UNKNOWN;
    }();
    if (message.empty()) {
        __android_log_print(priority, "AUI", "%s", AString(prefix).c_str());
    } else {
        __android_log_print(priority, AString(prefix).c_str(), "%s", AString(message).c_str());
    }
    if (!mLogFile) {
        return;
    }
#endif

    const auto seconds = std::time(nullptr);
    std::tm now {};
#if AUI_PLATFORM_WIN
    localtime_s(&now, &seconds);
#else
    localtime_r(&seconds, &now);
#endif
    const auto thread = AThread::current();
    const auto threadName = thread ? thread->threadName() : AString("?");
    fmt::memory_buffer line;
    auto out = std::back_inserter(line);
    fmt::format_to(out, "[{:%T}][{}]", now, threadName);
    if (!message.empty()) {
        fmt::format_to(out, "[{}]", prefix);
    }
    fmt::format_to(out, "[{}]: {}\n", levelName(level), message.empty() ? prefix : message);

    // A closed output stream must not throw from ~LogWriter().
    const auto writeLine = [&](auto file) {
        std::fwrite(line.data(), 1, line.size(), file);
        std::fflush(file);
    };
    std::unique_lock lock(mLogSync);
#if !AUI_PLATFORM_ANDROID
    writeLine(stdout);
#endif
    if (mLogFile) {
        writeLine(mLogFile->nativeHandle());
    }
}

void ALogger::setLogFileImpl(AString path) {
    mLogFile = AFileOutputStream(std::move(path));
    log(INFO, "Logger") << "Log file: " << mLogFile->path();
}

ALogger::~ALogger() { mLogFile.reset(); }

bool ALogger::isTraceImpl() {
    return std::getenv("AUI_TRACE") != nullptr;
}

void ALogger::addSink(_<ISink> sink) {
    std::unique_lock lock(mSinks);
    mSinks.value().push_back(std::move(sink));
}

void ALogger::removeSink(const _<ISink>& sink) {
    std::unique_lock lock(mSinks);
    std::erase(mSinks.value(), sink);
}

void ALogger::flush() {
    std::vector<_<ISink>> sinks;
    {
        std::unique_lock lock(mSinks);
        sinks = mSinks.value();
    }
    for (const auto& sink : sinks) {
        sink->flush();
    }
}

void ALogger::onLogged(std::function<void(const AString& prefix, const AString& message, Level level)> callback) {
    std::unique_lock lock(mSinks);
    auto& sinks = mSinks.value();
    std::erase(sinks, mLegacySink);
    mLegacySink = nullptr;
    if (callback) {
        mLegacySink = aui::ptr::manage_shared(new CallbackSink([callback = std::move(callback)](const Entry& entry) {
            callback(AString(entry.prefix), AString(entry.message), entry.level);
        }));
        sinks.push_back(mLegacySink);
    }
}
