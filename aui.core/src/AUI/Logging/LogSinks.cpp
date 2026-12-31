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
#include <AUI/Platform/AProcess.h>
#include <ctime>

namespace {
constexpr AStringView levelName(ALogger::Level level) noexcept {
    switch (level) {
        case ALogger::OFF: return "OFF";
        case ALogger::CRITICAL: return "CRITICAL";
        case ALogger::ERR: return "ERR";
        case ALogger::WARN: return "WARN";
        case ALogger::INFO: return "INFO";
        case ALogger::DEBUG: return "DEBUG";
        case ALogger::TRACE: return "TRACE";
    }
    return "UNKNOWN";
}

fmt::memory_buffer formatLine(const ALogger::Entry& entry) {
    const auto seconds = std::chrono::system_clock::to_time_t(entry.timestamp);
    std::tm now {};
#if AUI_PLATFORM_WIN
    localtime_s(&now, &seconds);
#else
    localtime_r(&seconds, &now);
#endif
    fmt::memory_buffer line;
    auto out = std::back_inserter(line);
    fmt::format_to(out, "[{:%T}][{}]", now, entry.threadName);
    if (!entry.message.empty()) {
        fmt::format_to(out, "[{}]", entry.prefix);
    }
    const auto text = entry.message.empty() ? entry.prefix : entry.message;
    fmt::format_to(out, "[{}]: {}\n", levelName(entry.level), text);
    return line;
}
}   // namespace

void ALogger::ConsoleSink::log(const Entry& entry) {
    const auto line = formatLine(entry);
    std::fwrite(line.data(), 1, line.size(), stdout);
    flush();
}

void ALogger::ConsoleSink::flush() { std::fflush(stdout); }

struct ALogger::FileSink::State {
    ARecursiveMutex mutex;
    Options options;
    AOptional<AFileOutputStream> file;
    std::chrono::steady_clock::time_point lastFlush = std::chrono::steady_clock::now();

    AFileOutputStream& stream() {
        if (!file) {
            const auto directory = APath::getDefaultPath(APath::TEMP).makeDirs();
            file.emplace(directory / "aui.{}.log"_format(AProcess::self()->getPid()), true);
        }
        return *file;
    }

    void flush() {
        if (file && file->nativeHandle()) {
            std::fflush(file->nativeHandle());
            lastFlush = std::chrono::steady_clock::now();
        }
    }
};

ALogger::FileSink::FileSink(DefaultFile) : mState(std::make_unique<State>()) {}

ALogger::FileSink::FileSink(APath path) : FileSink(std::move(path), Options {}) {}

ALogger::FileSink::FileSink(APath path, Options options) : mState(std::make_unique<State>()) {
    mState->options = options;
    mState->file.emplace(std::move(path), !options.truncate);
}

ALogger::FileSink::~FileSink() = default;

APath ALogger::FileSink::path() const {
    std::unique_lock lock(mState->mutex);
    return mState->stream().path();
}

void ALogger::FileSink::log(const Entry& entry) {
    const auto line = formatLine(entry);
    std::unique_lock lock(mState->mutex);
    auto& stream = mState->stream();
    if (!stream.nativeHandle()) {
        return; // Logging from the callback passed to doLogFileAccessSafe.
    }
    stream.write(line.data(), line.size());
    const auto& options = mState->options;
    if (rank(entry.level) <= rank(options.flushOn) ||
        (options.flushInterval.count() > 0 && std::chrono::steady_clock::now() - mState->lastFlush >= options.flushInterval)) {
        mState->flush();
    }
}

void ALogger::FileSink::flush() {
    std::unique_lock lock(mState->mutex);
    mState->flush();
}

void ALogger::FileSink::access(const std::function<void()>& action) {
    std::unique_lock lock(mState->mutex);
    auto& file = mState->stream();
    if (!file.nativeHandle()) {
        action();
        return;
    }
    file.close();
    ARaiiHelper reopen = [&] {
        try {
            file.open(true);
        } catch (...) {
            std::fputs("AUI: unable to reopen log file\n", stderr);
        }
    };
    action();
}
