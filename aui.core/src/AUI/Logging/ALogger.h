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

#include <AUI/Core.h>
#include <AUI/IO/APath.h>
#include <AUI/IO/AFileOutputStream.h>
#include <AUI/Util/ARaiiHelper.h>
#include <AUI/Thread/AMutexWrapper.h>
#include <AUI/Reflect/AReflect.h>
#include <AUI/Common/SharedPtr.h>
#include <atomic>
#include <functional>
#include <initializer_list>
#include <fmt/chrono.h>
#include <fmt/ostream.h>

class API_AUI_CORE ALogger;
class ALogCategory;

namespace aui {
    /// Returns the application logger. Its default file is opened on first use.
    API_AUI_CORE ALogger& logger();
}

/**
 * @brief A logger sends entries to its own set of sinks.
 * @ingroup core
 * @details
 * ```cpp
 * static const ALogCategory LOG_TAG { "player.decoder" };
 * aui::logger().info(LOG_TAG) << "Playing " << filename;
 * ALogger audit {
 *     _new<ALogger::FileSink>("audit.log"),
 *     _new<ALogger::ConsoleSink>(),
 * };
 * audit.info(LOG_TAG, "Opened {}", filename);
 * ```
 */
class API_AUI_CORE ALogger final {
public:
    /// CRITICAL reports an error without terminating the process. OFF is a threshold only.
    enum Level { INFO, WARN, ERR, DEBUG, TRACE, CRITICAL, OFF };

    /// The enum values preserve the original API order. Compare verbosity using rank().
    [[nodiscard]] static constexpr int rank(Level level) noexcept {
        switch (level) {
            case OFF: return 0;
            case CRITICAL: return 1;
            case ERR: return 2;
            case WARN: return 3;
            case INFO: return 4;
            case DEBUG: return 5;
            case TRACE: return 6;
        }
        return 0;
    }

    struct Config {
        AOptional<Level> level;
        AVector<std::pair<AString, Level>> categories;
    };

    /// Views are valid only during the callback. Copy any text you retain.
    struct Entry {
        Level level;
        AStringView prefix;
        AStringView message;
        std::chrono::system_clock::time_point timestamp;
        AStringView threadName;
    };

    /// Sinks may be called concurrently on different logging threads.
    class ISink {
    public:
        virtual ~ISink() = default;
        virtual void log(const Entry& entry) = 0;
        virtual void flush() {}
    };

    class CallbackSink final : public ISink {
    public:
        explicit CallbackSink(std::function<void(const Entry&)> callback) : mCallback(std::move(callback)) {}
        void log(const Entry& entry) override { mCallback(entry); }

    private:
        std::function<void(const Entry&)> mCallback;
    };

    class API_AUI_CORE ConsoleSink final : public ISink {
    public:
        void log(const Entry& entry) override;
        void flush() override;
    };

    class API_AUI_CORE FileSink final : public ISink {
        struct DefaultFile {};
    public:
        struct Options {
            bool truncate = false;
            Level flushOn = TRACE;
            /// Also flush on the first write after this interval. Zero disables the interval.
            std::chrono::milliseconds flushInterval {};
        };

        explicit FileSink(APath path);
        explicit FileSink(DefaultFile);
        FileSink(APath path, Options options);
        ~FileSink() override;
        void log(const Entry& entry) override;
        void flush() override;
        [[nodiscard]] APath path() const;

    private:
        friend class ALogger;
        struct State;
        std::unique_ptr<State> mState;
        void access(const std::function<void()>& action);
    };

    /// Local loggers have no implicit outputs. Each listed sink receives all enabled levels.
    explicit ALogger(std::initializer_list<_<ISink>> sinks = {});
    ~ALogger();
    ALogger(const ALogger&) = delete;
    ALogger& operator=(const ALogger&) = delete;

    /// Replace the programmatic level and category rules. The longest matching dotted name wins.
    void configure(const Config& config);
    /// Example: aui::logger().setLogLevel("aui.ui.task", ALogger::OFF);
    void setLogLevel(AStringView tag, Level level);
    void resetLogLevel(AStringView tag);
    void setDebugMode(bool debug);
    [[nodiscard]] bool isDebug() const { return isEnabled("", DEBUG); }
    [[nodiscard]] bool isTrace() const { return isEnabled("", TRACE); }
    [[nodiscard]] bool isEnabled(AStringView tag, Level level) const;
    [[nodiscard]] bool isEnabled(const ALogCategory& tag, Level level) const;

    using Filter = std::function<bool(const Entry&)>;
    /// Runs after formatting, before all sinks. A false result or exception drops the entry.
    void setFilter(Filter filter);
    void addSink(_<ISink> sink, Level level = TRACE);
    void setSinkLevel(const _<ISink>& sink, Level level);
    /// A callback already in progress may still complete after removal.
    void removeSink(const _<ISink>& sink);
    void flush() noexcept;

    [[deprecated("use addSink with ALogger::CallbackSink instead")]]
    void onLogged(std::function<void(const AString&, const AString&, Level)> callback);

    /// Replace the primary file without changing other outputs.
    void setLogFile(APath path);
    [[nodiscard]] APath logFile() const;
    /// Temporarily close the primary file and reopen it in append mode, including on exceptions.
    void doLogFileAccessSafe(const std::function<void()>& action);

    class API_AUI_CORE LogWriter {
    public:
        LogWriter(const LogWriter&) = delete;
        LogWriter& operator=(const LogWriter&) = delete;
        ~LogWriter() noexcept;
        explicit operator bool() const noexcept { return mEnabled; }

        template<typename T>
        LogWriter& operator<<(const T& value) noexcept {
            if (!mEnabled) {
                return *this;
            }
            try {
                auto out = std::back_inserter(mBuffer);
                if constexpr (std::is_constructible_v<std::string_view, const T&>) {
                    const std::string_view text(value);
                    if (!text.empty()) {
                        mBuffer.append(text.data(), text.data() + text.size());
                    }
                } else if constexpr (std::is_base_of_v<std::exception, T> && !std::is_base_of_v<AException, T>) {
                    *this << "(" << AReflect::name(&value) << ") " << value.what();
                } else if constexpr (std::same_as<T, std::chrono::seconds> || std::same_as<T, std::chrono::minutes> ||
                                     std::same_as<T, std::chrono::hours>) {
                    fmt::format_to(out, "{}", std::chrono::system_clock::time_point(value));
                } else if constexpr (fmt::is_formattable<T>::value) {
                    fmt::format_to(out, "{}", value);
                } else {
                    fmt::format_to(out, "{}", fmt::streamed(value));
                }
            } catch (...) {
                mEnabled = false;
            }
            return *this;
        }

    private:
        friend class ALogger;
        LogWriter(ALogger& logger, Level level, AStringView tag);
        LogWriter(ALogger& logger, Level level, const ALogCategory& tag);
        void format(fmt::string_view pattern, fmt::format_args args) noexcept;

        ALogger& mLogger;
        Level mLevel;
        bool mEnabled;
        AString mOwnedTag;
        AStringView mTag;
        fmt::basic_memory_buffer<char, 256> mBuffer;
    };

    template<typename Tag>
    LogWriter log(Level level, const Tag& tag) { return { *this, level, tag }; }

#define AUI_LOG_METHOD(name, severity)                                                                          \
    template<typename Tag>                                                                                      \
    LogWriter name(const Tag& tag) { return log(severity, tag); }                                                \
    template<typename Tag, typename... Args>                                                                    \
    void name(const Tag& tag, fmt::format_string<Args...> pattern, Args&&... args) {                             \
        auto writer = log(severity, tag);                                                                       \
        if (writer) {                                                                                           \
            writer.format(pattern.get(), fmt::make_format_args(args...));                                       \
        }                                                                                                       \
    }

    AUI_LOG_METHOD(critical, CRITICAL)
    AUI_LOG_METHOD(err, ERR)
    AUI_LOG_METHOD(warn, WARN)
    AUI_LOG_METHOD(info, INFO)
    AUI_LOG_METHOD(debug, DEBUG)
    AUI_LOG_METHOD(trace, TRACE)
#undef AUI_LOG_METHOD

private:
    friend ALogger& aui::logger();
    struct Global {};
    explicit ALogger(Global);
    struct State;
    std::unique_ptr<State> mState;
    void dispatch(Level level, AStringView tag, AStringView message) noexcept;
};

/**
 * @brief A literal category with a cached level mask for the application logger.
 * @ingroup core
 * @details Use a static category at frequent log sites. Local loggers apply their own rules to its name.
 */
class ALogCategory {
public:
    template<std::size_t N>
    consteval explicit ALogCategory(const char (&name)[N]) : mName(name, N - 1) {}

    [[nodiscard]] constexpr AStringView name() const noexcept { return mName; }
    [[nodiscard]] bool isEnabled(ALogger::Level level) const { return aui::logger().isEnabled(*this, level); }

private:
    friend class LogRules;
    AStringView mName;
    mutable std::atomic<std::uint64_t> mCache = 0;
};

namespace glm {
template <glm::length_t L, typename T, glm::qualifier Q>
inline std::ostream& operator<<(std::ostream& o, vec<L, T, Q> vec) {
    o << "{ ";
    for (std::size_t i = 0; i < L; ++i) {
        if (i != 0)
            o << ", ";
        o << vec[i];
    }
    o << " }";

    return o;
}

}   // namespace glm

template <glm::length_t L, typename T, glm::qualifier Q>
struct fmt::formatter<glm::vec<L, T, Q>> {
    constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

    template <typename Context>
    constexpr auto format(glm::vec<L, T, Q> vec, Context& ctx) const {
        auto out = ctx.out();
        out = format_to(out, FMT_STRING("{{ "));
        for (glm::length_t i = 0; i < L; ++i) {
            if (i == 0) {
                out = format_to(out, FMT_STRING("{}"), vec[i]);
            } else {
                out = format_to(out, FMT_STRING(", {}"), vec[i]);
            }
        }
        out = format_to(out, FMT_STRING(" }}"));
        return out;
    }

private:
};

#define AUI_LOG_IF_ENABLED(tag, level) \
    if (const auto& auiLogTag = (tag); !::aui::logger().isEnabled(auiLogTag, level)) {} else \
        ::aui::logger().log(level, auiLogTag)
#define ALOG_DEBUG(str) AUI_LOG_IF_ENABLED(str, ::ALogger::DEBUG)
#define ALOG_TRACE(str) AUI_LOG_IF_ENABLED(str, ::ALogger::TRACE)

#include <AUI/Traits/strings.h>
