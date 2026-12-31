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
#include "LogRules.h"

namespace {
// A filter or sink may report its own errors. Never feed them back into the logging pipeline.
thread_local bool gDispatching = false;

template<class Fn>
void safely(Fn&& fn) noexcept {
    try {
        fn();
    } catch (...) {
        std::fputs("AUI: log delivery failed\n", stderr);
    }
}
}   // namespace

struct ALogger::State {
    struct Destination {
        _<ISink> sink;
        Level level = TRACE;
    };

    struct Outputs {
        AVector<Destination> destinations;
        _<Filter> filter;
        _<ISink> legacy;

        void remove(const _<ISink>& sink) {
            std::erase_if(destinations, [&](const Destination& d) { return d.sink == sink; });
        }

        _<FileSink> file() const {
            for (const auto& d : destinations) {
                if (auto file = _cast<FileSink>(d.sink)) {
                    return file;
                }
            }
            return nullptr;
        }
    };

    explicit State(bool global) : rules(global) {}

    LogRules rules;
    AMutex mutex;
    _<Outputs> outputs = _new<Outputs>();

    _<const Outputs> snapshot() {
        std::unique_lock lock(mutex);
        return outputs;
    }

    // Only configuration changes copy the sink list. Retire the old callbacks outside the lock.
    template<class Change>
    void update(Change change) {
        _<Outputs> next;
        std::unique_lock lock(mutex);
        next = _new<Outputs>(*outputs);
        change(*next);
        Level mostVerbose = OFF;
        for (const auto& d : next->destinations) {
            if (rank(d.level) > rank(mostVerbose)) {
                mostVerbose = d.level;
            }
        }
        rules.setSinkLevel(mostVerbose);
        outputs.swap(next);
    }
};

#if AUI_PLATFORM_ANDROID
#include <android/log.h>

namespace {
class AndroidSink final : public ALogger::ISink {
public:
    void log(const ALogger::Entry& entry) override {
        const auto priority = [](ALogger::Level level) {
            switch (level) {
                case ALogger::OFF: return ANDROID_LOG_SILENT;
                case ALogger::CRITICAL: return ANDROID_LOG_FATAL;
                case ALogger::ERR: return ANDROID_LOG_ERROR;
                case ALogger::WARN: return ANDROID_LOG_WARN;
                case ALogger::INFO: return ANDROID_LOG_INFO;
                case ALogger::DEBUG: return ANDROID_LOG_DEBUG;
                case ALogger::TRACE: return ANDROID_LOG_VERBOSE;
            }
            return ANDROID_LOG_UNKNOWN;
        };
        const auto tag = entry.message.empty() ? AString("AUI") : AString(entry.prefix);
        const auto message = entry.message.empty() ? entry.prefix : entry.message;
        __android_log_write(priority(entry.level), tag.c_str(), AString(message).c_str());
    }
};
}   // namespace
#endif

ALogger::ALogger(Global) : mState(std::make_unique<State>(true)) {
#if AUI_PLATFORM_ANDROID
    addSink(_new<AndroidSink>());
#else
    addSink(_new<ConsoleSink>());
#endif
#if !AUI_PLATFORM_EMSCRIPTEN
    addSink(_new<FileSink>(FileSink::DefaultFile {}));
#endif
#ifdef AUI_SHARED_PTR_FIND_INSTANCES
    warn("aui.core.pointers") << "AUI_SHARED_PTR_FIND_INSTANCES captures a stacktrace for every shared pointer";
#endif
}

ALogger::ALogger(std::initializer_list<_<ISink>> sinks) : mState(std::make_unique<State>(false)) {
    mState->update([&](State::Outputs& outputs) {
        for (const auto& sink : sinks) {
            if (sink) {
                outputs.destinations.push_back({ .sink = sink });
            }
        }
    });
}

ALogger::~ALogger() { flush(); }

ALogger& aui::logger() {
    static ALogger instance(ALogger::Global {});
    return instance;
}

void ALogger::configure(const Config& config) { mState->rules.configure(config); }
void ALogger::setLogLevel(AStringView name, Level level) { mState->rules.setLogLevel(name, level); }
void ALogger::resetLogLevel(AStringView name) { mState->rules.resetLogLevel(name); }
void ALogger::setDebugMode(bool debug) { mState->rules.setDebugMode(debug); }

bool ALogger::isEnabled(AStringView tag, Level level) const {
    return mState->rules.isEnabled(tag, level);
}

bool ALogger::isEnabled(const ALogCategory& tag, Level level) const {
    return mState->rules.isEnabled(tag, level);
}

ALogger::LogWriter::LogWriter(ALogger& logger, Level level, AStringView tag)
  : mLogger(logger), mLevel(level), mEnabled(logger.isEnabled(tag, level)),
    mOwnedTag(mEnabled ? AString(tag) : AString()), mTag(mOwnedTag) {}

ALogger::LogWriter::LogWriter(ALogger& logger, Level level, const ALogCategory& tag)
  : mLogger(logger), mLevel(level), mEnabled(logger.isEnabled(tag, level)), mTag(tag.name()) {}

void ALogger::LogWriter::format(fmt::string_view pattern, fmt::format_args args) noexcept {
    try {
        fmt::vformat_to(std::back_inserter(mBuffer), pattern, args);
    } catch (...) {
        mEnabled = false;
    }
}

ALogger::LogWriter::~LogWriter() noexcept {
    if (mEnabled) {
        mLogger.dispatch(mLevel, mTag, AStringView(mBuffer.data(), mBuffer.size()));
    }
}

void ALogger::dispatch(Level level, AStringView tag, AStringView message) noexcept {
    if (std::exchange(gDispatching, true)) {
        return;
    }
    ARaiiHelper reset = [] { gDispatching = false; };
    safely([&] {
        const auto outputs = mState->snapshot();
        const auto thread = AThread::current();
        const auto name = thread ? thread->threadName() : AString("?");
        const Entry entry {
            .level = level,
            .prefix = tag,
            .message = message,
            .timestamp = std::chrono::system_clock::now(),
            .threadName = name,
        };
        if (outputs->filter && !(*outputs->filter)(entry)) {
            return;
        }
        for (const auto& d : outputs->destinations) {
            if (rank(level) <= rank(d.level)) {
                safely([&] { d.sink->log(entry); });
            }
        }
    });
}

void ALogger::flush() noexcept {
    if (std::exchange(gDispatching, true)) {
        return;
    }
    ARaiiHelper reset = [] { gDispatching = false; };
    safely([&] {
        const auto outputs = mState->snapshot();
        for (const auto& d : outputs->destinations) {
            safely([&] { d.sink->flush(); });
        }
    });
}

void ALogger::setFilter(Filter filter) {
    auto next = filter ? _new<Filter>(std::move(filter)) : nullptr;
    mState->update([&](State::Outputs& outputs) { outputs.filter = std::move(next); });
}

void ALogger::addSink(_<ISink> sink, Level level) {
    if (sink) {
        mState->update([&](State::Outputs& outputs) {
            outputs.destinations.push_back({ .sink = std::move(sink), .level = level });
        });
    }
}

void ALogger::setSinkLevel(const _<ISink>& sink, Level level) {
    mState->update([&](State::Outputs& outputs) {
        for (auto& d : outputs.destinations) {
            if (d.sink == sink) {
                d.level = level;
            }
        }
    });
}

void ALogger::removeSink(const _<ISink>& sink) {
    mState->update([&](State::Outputs& outputs) { outputs.remove(sink); });
}

void ALogger::onLogged(std::function<void(const AString&, const AString&, Level)> callback) {
    _<ISink> next;
    if (callback) {
        next = _new<CallbackSink>([cb = std::move(callback)](const Entry& entry) {
            cb(AString(entry.prefix), AString(entry.message), entry.level);
        });
    }
    mState->update([&](State::Outputs& outputs) {
        outputs.remove(outputs.legacy);
        outputs.legacy = next;
        if (next) {
            outputs.destinations.push_back({ .sink = next });
        }
    });
}

void ALogger::setLogFile(APath path) {
    auto file = _new<FileSink>(std::move(path));
    mState->update([&](State::Outputs& outputs) {
        for (auto& d : outputs.destinations) {
            if (_cast<FileSink>(d.sink)) {
                d.sink = file;
                return;
            }
        }
        outputs.destinations.push_back({ .sink = file });
    });
}

APath ALogger::logFile() const {
    if (auto file = mState->snapshot()->file()) {
        return file->path();
    }
    throw AException("Logger has no file sink");
}

void ALogger::doLogFileAccessSafe(const std::function<void()>& action) {
    if (auto file = mState->snapshot()->file()) {
        file->access(action);
        return;
    }
    action();
}
