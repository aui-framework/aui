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

#include "LogRules.h"
#include <AUI/Common/AStringVector.h>
#include <algorithm>
#include <array>
#include <cstdlib>

namespace {
using Level = ALogger::Level;
using Mask = std::uint8_t;

constexpr Mask bit(Level level) noexcept { return Mask(1u << ALogger::rank(level)); }

constexpr Mask through(Level level) noexcept {
    // All bits through this rank except bit zero (OFF).
    return Mask((bit(level) - 1u) << 1);
}

constexpr std::uint64_t pack(std::uint64_t revision, Mask mask) noexcept { return (revision << 8) | mask; }

constexpr bool current(std::uint64_t cache, std::uint64_t revision) noexcept { return (cache >> 8) == revision; }

Mask initialMask(bool global) {
    Mask mask = through(ALogger::INFO);
    if (global && AUI_DEBUG) {
        mask |= bit(ALogger::DEBUG);
    }
    if (global && std::getenv("AUI_TRACE")) {
        mask |= bit(ALogger::TRACE);
    }
    return mask;
}

AOptional<Level> parseLevel(AStringView value) {
    static constexpr auto LEVELS = std::to_array<std::pair<AStringView, Level>>({
        { "OFF", ALogger::OFF },
        { "CRITICAL", ALogger::CRITICAL },
        { "ERR", ALogger::ERR },
        { "ERROR", ALogger::ERR },
        { "WARN", ALogger::WARN },
        { "INFO", ALogger::INFO },
        { "DEBUG", ALogger::DEBUG },
        { "TRACE", ALogger::TRACE },
    });
    const auto name = value.trim().uppercase();
    for (const auto& [key, level] : LEVELS) {
        if (key == name) {
            return level;
        }
    }
    return std::nullopt;
}

constexpr auto PERFORMANCE_CATEGORIES = std::to_array<AStringView>({
    "aui.ui.task",
    "aui.ui.queue",
    "aui.ui.layout",
    "aui.ui.render",
    "aui.core.pointers",
});
}   // namespace

LogRules::LogRules(bool global)
    : mGlobal(global)
    , mInitialMask(initialMask(global))
    , mDefaultMask(mInitialMask)
    , mSinkMask(through(ALogger::TRACE)) {
    const auto rules = global ? std::getenv("AUI_LOG") : nullptr;
    if (!rules) {
        return;
    }
    for (const auto& rule : AStringView(rules).split(',')) {
        const auto separator = rule.find('=');
        if (separator == AString::NPOS) {
            continue;
        }
        const auto name = rule.substr(0, separator).trim();
        if (name.empty()) {
            continue;
        }
        if (const auto level = parseLevel(rule.substr(separator + 1))) {
            mEnvironment[AString(name)] = *level;
        }
    }
}

Mask LogRules::maskFor(AStringView name) const {
    if (mOverrides.empty() && mEnvironment.empty()) {
        return mDefaultMask & mSinkMask;
    }
    const auto lookup = [&](AStringView key) -> AOptional<Level> {
        if (auto it = mOverrides.find(key); it != mOverrides.end()) {
            return it->second;
        }
        if (auto it = mEnvironment.find(key); it != mEnvironment.end()) {
            return it->second;
        }
        return std::nullopt;
    };

    // Walk whole components, starting with the most specific rule.
    for (;;) {
        if (auto level = lookup(name)) {
            return through(*level) & mSinkMask;
        }
        if (std::ranges::find(PERFORMANCE_CATEGORIES, name) != PERFORMANCE_CATEGORIES.end()) {
            if (auto level = lookup("Performance")) {
                return through(*level) & mSinkMask;
            }
        }
        const auto dot = name.rfind('.');
        if (dot == AStringView::NPOS) {
            break;
        }
        name = name.substr(0, dot);
    }
    return mDefaultMask & mSinkMask;
}

bool LogRules::isEnabled(AStringView name, Level level) const {
    std::shared_lock lock(mMutex);
    return (maskFor(name) & bit(level)) != 0;
}

bool LogRules::isEnabled(const ALogCategory& category, Level level) const {
    // The category's single cache belongs to the application logger only.
    if (!mGlobal || !std::atomic<std::uint64_t>::is_always_lock_free) {
        return isEnabled(category.name(), level);
    }
    const auto revision = mRevision.load(std::memory_order_acquire);
    const auto cached = category.mCache.load(std::memory_order_relaxed);
    if (current(cached, revision)) {
        return (cached & bit(level)) != 0;
    }

    // Re-read the revision under the lock so it describes exactly the rules used to compute this mask.
    std::shared_lock lock(mMutex);
    const auto mask = maskFor(category.name());
    category.mCache.store(pack(mRevision.load(std::memory_order_relaxed), mask), std::memory_order_relaxed);
    return (mask & bit(level)) != 0;
}

void LogRules::invalidate() {
    if (mGlobal && std::atomic<std::uint64_t>::is_always_lock_free) {
        mRevision.fetch_add(1, std::memory_order_release);
    }
}

void LogRules::configure(const ALogger::Config& config) {
    Levels overrides;
    for (const auto& [name, level] : config.categories) {
        overrides[name] = level;
    }
    std::unique_lock lock(mMutex);
    mOverrides.swap(overrides);
    mDefaultMask = config.level ? through(*config.level) : mInitialMask;
    invalidate();
}

void LogRules::setLogLevel(AStringView name, Level level) {
    std::unique_lock lock(mMutex);
    mOverrides[AString(name)] = level;
    invalidate();
}

void LogRules::resetLogLevel(AStringView name) {
    std::unique_lock lock(mMutex);
    if (mOverrides.erase(AString(name))) {
        invalidate();
    }
}

void LogRules::setDebugMode(bool enabled) {
    std::unique_lock lock(mMutex);
    if (enabled) {
        mDefaultMask |= bit(ALogger::DEBUG);
    } else {
        mDefaultMask &= ~bit(ALogger::DEBUG);
    }
    invalidate();
}

void LogRules::setSinkLevel(Level level) {
    std::unique_lock lock(mMutex);
    if (mSinkMask != through(level)) {
        mSinkMask = through(level);
        invalidate();
    }
}
