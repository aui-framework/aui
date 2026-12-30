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

#include <array>

#include "AUI/Common/ADeque.h"
#include "AUI/Logging/ALogger.h"

namespace aui::remote {

namespace {

constexpr std::size_t LOG_CAPACITY = 2'000;

struct LogLevel {
    ALogger::Level level;
    AStringView name;
};

constexpr std::array LOG_LEVELS = {
    LogLevel { ALogger::CRITICAL, "critical" },
    LogLevel { ALogger::ERR, "error" },
    LogLevel { ALogger::WARN, "warn" },
    LogLevel { ALogger::INFO, "info" },
    LogLevel { ALogger::DEBUG, "debug" },
    LogLevel { ALogger::TRACE, "trace" },
};

ALogger::Level parseLevel(AStringView name) {
    for (const auto& entry : LOG_LEVELS) {
        if (entry.name == name) {
            return entry.level;
        }
    }
    throw RpcException(rpc_code::INVALID_PARAMS, "unknown level: {}"_format(name),
                       "critical, error, warn, info, debug or trace");
}

AStringView levelName(ALogger::Level level) {
    for (const auto& entry : LOG_LEVELS) {
        if (entry.level == level) {
            return entry.name;
        }
    }
    return "unknown";
}

/// Keeps the recent log entries; every entry gets a growing sequence number so a client can ask for what is new.
class LogBuffer final : public ALogger::ISink {
public:
    void log(const ALogger::Entry& entry) override {
        std::lock_guard lock(mMutex);
        mEntries.push_back(Stored { mNext++, entry.level, AString(entry.prefix), AString(entry.message) });
        if (mEntries.size() > LOG_CAPACITY) {
            mEntries.pop_front();
        }
    }

    AJson query(std::uint64_t since, AOptional<ALogger::Level> maxLevel, std::size_t limit) {
        std::lock_guard lock(mMutex);
        aui::impl::JsonArray entries;
        for (const auto& e : mEntries) {
            if (e.seq < since || (maxLevel && ALogger::rank(e.level) > ALogger::rank(*maxLevel))) {
                continue;
            }
            entries.push_back(AJson {
              { "seq", static_cast<std::int64_t>(e.seq) },
              { "level", AString(levelName(e.level)) },
              { "tag", e.prefix },
              { "message", e.message },
            });
        }
        // the most recent ones
        while (entries.size() > limit) {
            entries.erase(entries.begin());
        }
        return AJson {
            { "entries", AJson(std::move(entries)) },
            { "next", static_cast<std::int64_t>(mNext) },
        };
    }

private:
    struct Stored {
        std::uint64_t seq;
        ALogger::Level level;
        AString prefix;
        AString message;
    };
    std::mutex mMutex;
    ADeque<Stored> mEntries;
    std::uint64_t mNext = 0;
};

// Removing a sink stops new deliveries. An in-flight log call still owns the buffer until it returns.
struct LogSubscription {
    _<LogBuffer> buffer = _new<LogBuffer>();

    LogSubscription() { aui::logger().addSink(buffer); }
    ~LogSubscription() { aui::logger().removeSink(buffer); }
};

}   // namespace

void registerDiagnosticsMethods(JsonRpcDispatcher& dispatcher) {
    auto logs = _new<LogSubscription>();

    // since is the next sequence number returned by the previous call. level is the most verbose level to include.
    dispatcher.registerMethod("diag.log", JsonRpcDispatcher::SyncHandler([logs](const AJson& params) {
        const std::uint64_t since = params.containsOpt("since") ? std::uint64_t(params["since"].asInt()) : 0;
        const std::size_t limit = params.containsOpt("limit") ? std::size_t(std::max(0, params["limit"].asInt())) : 200;
        AOptional<ALogger::Level> level;
        if (auto l = params.containsOpt("level")) {
            level = parseLevel(l->asString().lowercase());
        }
        return logs->buffer->query(since, level, limit);
    }));
}

}   // namespace aui::remote
