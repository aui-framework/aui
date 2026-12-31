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

#include "ALogger.h"
#include <AUI/Common/AMap.h>
#include <AUI/Thread/AMutex.h>
#include <atomic>
#include <cstdint>

class LogRules {
public:
    explicit LogRules(bool global);

    [[nodiscard]] bool isEnabled(AStringView name, ALogger::Level level) const;
    [[nodiscard]] bool isEnabled(const ALogCategory& category, ALogger::Level level) const;

    void configure(const ALogger::Config& config);
    void setLogLevel(AStringView name, ALogger::Level level);
    void resetLogLevel(AStringView name);
    void setDebugMode(bool enabled);
    void setSinkLevel(ALogger::Level level);

private:
    using Levels = AMap<AString, ALogger::Level, std::less<>>;

    const bool mGlobal;
    const std::uint8_t mInitialMask;
    std::atomic<std::uint64_t> mRevision = 1;
    mutable ASharedMutex mMutex;
    Levels mEnvironment;
    Levels mOverrides;
    std::uint8_t mDefaultMask;
    std::uint8_t mSinkMask;

    // Called with mMutex held.
    [[nodiscard]] std::uint8_t maskFor(AStringView name) const;
    void invalidate();
};
