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

#include <cstddef>
#include <string>
#include <AUI/Core.h>

template <typename StoredType, std::size_t MaxSize>
class AStaticVector;

/**
 * @brief Represents a single 32-bit char.
 * @ingroup core
 */
class API_AUI_CORE AChar {
private:
    char32_t mValue;

    static constexpr bool isValidUnicode(char32_t codePoint) {
        return codePoint <= 0x10FFFF &&
               (codePoint < 0xD800 || codePoint > 0xDFFF);
    }

public:
    constexpr static char32_t INVALID_CHAR = 0xFFFD;

    constexpr AChar() : mValue(0) {}

    constexpr AChar(char c) : mValue(static_cast<char32_t>(static_cast<unsigned char>(c))) {}

    constexpr AChar(char8_t c): mValue(static_cast<char32_t>(c)) {}

    constexpr AChar(wchar_t c): mValue(static_cast<char32_t>(c)) {
        if constexpr (sizeof(wchar_t) == 2) {
            if (c >= 0xD800 && c <= 0xDFFF) {
                mValue = INVALID_CHAR;
            }
        } else {
            if (!isValidUnicode(mValue)) {
                mValue = INVALID_CHAR;
            }
        }
    }

    constexpr AChar(char16_t c): mValue(static_cast<char32_t>(c)) {
        if (c >= 0xD800 && c <= 0xDFFF) {
            mValue = INVALID_CHAR;
        }
    }

    constexpr AChar(char32_t c): mValue(isValidUnicode(c) ? c : INVALID_CHAR) {}

    /**
     * @return whether `unit` is the first half of a UTF-16 surrogate pair.
     */
    [[nodiscard]]
    static constexpr bool isHighSurrogate(char16_t unit) noexcept {
        return unit >= 0xD800 && unit <= 0xDBFF;
    }

    /**
     * @return whether `unit` is the second half of a UTF-16 surrogate pair.
     */
    [[nodiscard]]
    static constexpr bool isLowSurrogate(char16_t unit) noexcept {
        return unit >= 0xDC00 && unit <= 0xDFFF;
    }

    /**
     * @brief Decodes a UTF-16 surrogate pair.
     * @details `high` and `low` must satisfy `isHighSurrogate` and `isLowSurrogate`.
     */
    [[nodiscard]]
    static constexpr AChar fromSurrogatePair(char16_t high, char16_t low) noexcept {
        const auto highBits = static_cast<char32_t>(high) - 0xD800U;
        const auto lowBits = static_cast<char32_t>(low) - 0xDC00U;
        return AChar(static_cast<char32_t>(0x10000U + (highBits << 10U) + lowBits));
    }

    [[nodiscard]]
    constexpr bool digit() const {
        return mValue >= '0' && mValue <= '9';
    }

    [[nodiscard]]
    constexpr bool alpha() const {
        return (mValue >= 'a' && mValue <= 'z') || (mValue >= 'A' && mValue <= 'Z');
    }

    [[nodiscard]]
    constexpr bool alnum() const {
        return alpha() || digit();
    }

    [[nodiscard]]
    constexpr bool isAscii() const {
        return mValue <= 0x7F;
    }

    /**
     * @return whether this is a C0 control character (below U+0020) or DEL.
     */
    [[nodiscard]]
    constexpr bool isAsciiControl() const noexcept {
        return mValue < 0x20 || mValue == 0x7F;
    }

    /**
     * @return number of UTF-16 code units that encode this character.
     */
    [[nodiscard]]
    constexpr size_t utf16Length() const noexcept {
        return mValue >= 0x10000 ? 2 : 1;
    }

    [[nodiscard]]
    constexpr char asAscii() const {
        return isAscii() ? static_cast<char>(mValue) : ' ';
    }

    AStaticVector<char, 4> toUtf8() const noexcept;
    std::string toString() const;

    constexpr char32_t codepoint() const noexcept {
        return mValue;
    }

    constexpr operator char32_t() const noexcept {
        return mValue;
    }
};

constexpr inline bool operator==(AChar lhs, AChar rhs) noexcept {
    return lhs.codepoint() == rhs.codepoint();
}

constexpr inline bool operator==(AChar lhs, char rhs) noexcept {
    return lhs == AChar(rhs);
}
constexpr inline bool operator==(AChar lhs, char32_t rhs) noexcept {
    return lhs == AChar(rhs);
}
constexpr inline bool operator==(char lhs, AChar rhs) noexcept {
    return AChar(lhs) == rhs;
}
constexpr inline bool operator==(char32_t lhs, AChar rhs) noexcept {
    return AChar(lhs) == rhs;
}

static_assert(sizeof(AChar) == 4, "AChar should be exact 4 bytes");
