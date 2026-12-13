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

#include <algorithm>
#include <string>
#include <string_view>
#include <iostream>
#include <AUI/Core.h>
#include <AUI/Traits/values.h>
#include <AUI/Common/ASet.h>
#include <AUI/Common/AUtf8.hpp>
#include <AUI/Common/AStringView.h>
#include <optional>
#include <span>
#include <concepts>
#include <fmt/core.h>
#if AUI_PLATFORM_ANDROID
#include <range/v3/all.hpp>
#endif

class API_AUI_CORE AByteBuffer;
class API_AUI_CORE AByteBufferView;
class API_AUI_CORE AUtf8View;

/**
 * @brief Owned UTF-8 string with rich conversion, parsing, and manipulation APIs.
 * @ingroup core
 * @details
 * `AString` is the primary string type in AUI. It inherits from `std::string` and stores its data as a
 * null-terminated UTF-8 byte sequence, making it fully compatible with standard C++ APIs while adding
 * higher-level functionality.
 *
 * ## Encoding model
 * All content is stored as UTF-8. Positions and sizes (`length()`, `substr()`, `insert()`, `erase()`, `find()`) are
 * measured in bytes, exactly as in `std::string`. Text-aware operations (`trim()` with a set of symbols, `uppercase()`,
 * `lowercase()`) understand Unicode. To work with positions in terms of characters, use `utf8()`, which returns an
 * `AUtf8View`. `bytes()` gives access to the underlying byte storage.
 *
 * ## Construction
 * `AString` can be constructed from any common character type:
 * ```cpp
 * AString a = "hello";    // const char* (UTF-8)
 * AString b = u8"hello";  // const char8_t* (UTF-8)
 * AString c = u"hello";   // const char16_t* (UTF-16)
 * AString d = U"hello";   // const char32_t* (UTF-32)
 * AString e = AString::fromLatin1("caf\xe9"); // Latin-1 -> UTF-8
 * ```
 *
 * ## Encoding conversion
 * Convert to other encodings on demand - the internal UTF-8 storage is never mutated:
 * ```cpp
 * std::u16string utf16 = str.toUtf16();
 * AByteBuffer raw = str.encode(AStringEncoding::UTF16);
 * ```
 *
 * ## String manipulation
 * ```cpp
 * AString s = "  Hello, World!  ";
 * s.trim();                        // "Hello, World!"
 * s.replaceAll("World", "AUI");    // "Hello, AUI!"
 * auto parts = s.split(", ");      // AStringVector{"Hello", "AUI!"}
 * ```
 *
 * ## Numeric parsing
 * Parsing methods return [AOptional] to signal failure without exceptions:
 * ```cpp
 * AOptional<int32_t>  i = AString("42").toInt();      // 42
 * AOptional<double>   d = AString("3.14").toDouble(); // 3.14
 * AOptional<int32_t>  x = AString("bad").toInt();     // nullopt
 * ```
 *
 * ## Numeric formatting
 * ```cpp
 * AString s1 = AString::number(42);     // "42"
 * AString s2 = AString::number(3.14f);  // "3.14" (trailing zeros stripped)
 * AString s3 = AString::numberHex(255); // "ff"
 * ```
 *
 * !!! note
 *
 *     For non-owning string references, prefer [AStringView]. For iterating over individual Unicode code points, use
 *     `AUtf8View` via `utf8()`.
 *
 * See also: [AStringView], `AUtf8View`, [AByteBuffer], [AStringVector].
 */
class API_AUI_CORE AString: public std::string {
private:
    friend struct std::hash<AString>;
    using super = std::string;

public:

    using value_type = super::value_type;
    using bytes_type = super;

    using iterator = super::iterator;
    using const_iterator = super::const_iterator;
    using reverse_iterator = super::reverse_iterator;
    using const_reverse_iterator = super::const_reverse_iterator;

    auto constexpr static NPOS = super::npos;

    static AString numberHex(int i);

    template<typename T, std::enable_if_t<std::is_integral_v<std::decay_t<T>> || std::is_floating_point_v<std::decay_t<T>>, int> = 0>
    static AString number(T i) noexcept {
        if constexpr (std::is_same_v<bool, std::decay_t<T>>) {
            if (i) return "true";
            return "false";
        } else {
            auto v = std::to_string(i);
            if constexpr (std::is_floating_point_v<T>) {
                // remove trailing zeros
                v.erase(v.find_last_not_of('0') + 1, std::string::npos);
                v.erase(v.find_last_not_of('.') + 1, std::string::npos);
            }
            return v;
        }
    }

    static constexpr auto TO_NUMBER_BASE_BIN = AStringView::TO_NUMBER_BASE_BIN;
    static constexpr auto TO_NUMBER_BASE_OCT = AStringView::TO_NUMBER_BASE_OCT;
    static constexpr auto TO_NUMBER_BASE_DEC = AStringView::TO_NUMBER_BASE_DEC;
    static constexpr auto TO_NUMBER_BASE_HEX = AStringView::TO_NUMBER_BASE_HEX;

    template<class T>
    constexpr static size_type strLength(const T* str) noexcept {
        if (str == nullptr) {
            return 0;
        }
        size_type length = 0;
        while (str[length] != T()) {
            ++length;
        }
        return length;
    }

    static AString fromUtf8(std::string_view buffer);
    static AString fromUtf8(AByteBufferView buffer);
    static AString fromUtf8(const char* str);
    static AString fromUtf16(std::u16string_view buffer);
    static AString fromUtf32(std::u32string_view buffer);
    static AString fromLatin1(std::string_view buffer);
    static AString fromLatin1(const char* str);

    AString();

    AString(const AString& other);

    AString(AString&& other) noexcept;

    AString(AByteBufferView buffer, AStringEncoding encoding);

    AString(std::span<const std::byte> bytes, AStringEncoding encoding);

    AString(super::const_iterator begin, super::const_iterator end);

    template <typename InputIterator>
#if AUI_PLATFORM_ANDROID
    requires std::is_same_v<ranges::iter_value_t<InputIterator>, char>
#else
    requires std::is_same_v<std::iter_value_t<InputIterator>, char>
#endif
    AString(InputIterator first, InputIterator last) {
        auto count = std::distance(first, last);
        if (count > 0) {
            reserve(count);
        }
        for (auto it = first; it != last; ++it) {
            push_back(*it);
        }
    }

    AString(const char* utf8_bytes, size_type length);

    AString(const char* begin, const char* end);

    AString(const char* utf8_bytes) : AString(utf8_bytes, strLength(utf8_bytes)) {}

    AString(const char8_t* utf8_bytes, size_type length) : AString(aui::detail::pointer_cast<char>(utf8_bytes), length) {}

    AString(const char8_t* utf8_bytes) : AString(utf8_bytes, strLength(utf8_bytes)) {}

    AString(std::u8string_view utf8_string) : AString(utf8_string.data(), utf8_string.size()) {}

    AString(const char16_t* utf16_bytes, size_type length);

    AString(const char16_t* utf16_bytes) : AString(utf16_bytes, strLength(utf16_bytes)) {}

    AString(std::u16string_view utf16_string) : AString(utf16_string.data(), utf16_string.size()) {}

    AString(const char32_t* utf32_bytes, size_type length);

    AString(const char32_t* utf32_bytes) : AString(utf32_bytes, strLength(utf32_bytes)) {}

    AString(std::u32string_view utf32_string) : AString(utf32_string.data(), utf32_string.size()) {}

    AString(AStringView view);

    AString(std::string_view view);

    AString(const super& other);

    AString(super&& other);

    AString(AChar c);

    AString(size_type n, AChar c);
    
    AString(size_type n, char32_t c) : AString(n, AChar(c)) {}

    AString(size_type n, char16_t c) : AString(n, AChar(c)) {}

    AString(size_type n, char c) : AString(n, AChar(c)) {}

    AString(std::initializer_list<AChar> il) {
        reserve(il.size());
        for (AChar c : il) {
            push_back(c);
        }
    }

    ~AString() = default;

    using super::push_back;

    using super::insert;

    void insert(size_type pos, AStringView str);

    void insert(size_type pos, AChar c);

    /**
     * @brief Encodes the string into a null-terminated byte buffer using the specified encoding.
     * See also: `bytes`, `toUtf16`, `toUtf32`.
     */
    AByteBuffer encode(AStringEncoding encoding) const;

    /**
     * @brief Encodes the UTF-8 string into a UTF-16 string
     * See also: `bytes`, `encode`.
     */
    std::u16string toUtf16() const {
        return view().toUtf16();
    }

    /**
     * @brief Encodes the UTF-8 string into a UTF-32 string
     * See also: `bytes`, `encode`.
     */
    std::u32string toUtf32() const {
        return view().toUtf32();
    }

    /**
     * @brief Returns a view of the raw UTF-8 encoded byte data.
     * See also: `encode`.
     */
    constexpr bytes_type& bytes() noexcept {
        return *this;
    }

    /**
     * @brief Returns a view of the raw UTF-8 encoded byte data.
     * See also: `encode`.
     */
    constexpr const bytes_type& bytes() const noexcept {
        return *this;
    }

    /**
     * @brief Compatibility method. Guarantees std::string with UTF-8
     * See also: `bytes`.
     */
    std::string& toStdString() {
        return *this;
    }

    /**
     * @brief Compatibility method. Guarantees std::string with UTF-8
     * See also: `bytes`.
     */
    const std::string& toStdString() const {
        return *this;
    }

    /**
     * @brief Implicitly converts to [AStringView].
     * @note Intentionally available for rvalues as well: the conversion is consumed within a single expression
     *       (`AString::fromUtf8(AString("x").bytes())`, `log(AString("x"))`); deleting it would reject such safe
     *       uses. Only binding the conversion result to a name outlives the temporary - avoid that.
     */
    operator AStringView() const noexcept;

    /**
     * @brief Creates a view of the string's character data.
     * @details
     * The returned [AStringView] refers into this string: it is valid while this string is alive and unmodified.
     *
     * @note The rvalue overloads of all view-returning functions of [AString] (view, substr, trim*, utf8) are deleted:
     *       called on a temporary `AString`, the returned view would dangle because the temporary is destroyed at the
     *       end of the full expression. Store the string in a named variable, or copy the result within the same
     *       expression: `AString(view)`.
     */
    AStringView view() const& noexcept {
        return this->operator AStringView();
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView view() const&& noexcept = delete;

    /**
     * @brief Returns a substring `[pos, pos + count)`.
     * @param pos The starting position of the substring.
     * @param count The number of bytes to include in the substring.
     * If the requested substring extends past the end of the string, i.e. the count is greater than `size() - pos`
     * (e.g. if `count == npos`), the returned substring is `[pos, size())`.
     *
     * `pos` and `count` are interpreted as byte positions. Be careful not to cut a multibyte character in half; use
     * `utf8().substr()` to count in Unicode characters.
     */
    [[nodiscard]]
    AStringView substr(size_type pos = 0, size_type count = npos) const& noexcept {
        return view().substr(pos, count);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView substr(size_type pos = 0, size_type count = npos) const&& noexcept = delete;

    /// @copydoc AStringView::trimLeft() const
    [[nodiscard]]
    AStringView trimLeft() const& {
        return view().trimLeft();
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trimLeft() const&& = delete;

    /// @copydoc AStringView::trimRight() const
    [[nodiscard]]
    AStringView trimRight() const& {
        return view().trimRight();
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trimRight() const&& = delete;

    /// @copydoc AStringView::trim() const
    [[nodiscard]]
    AStringView trim() const& {
        return view().trim();
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trim() const&& = delete;

    /// @copydoc AStringView::trimLeft(AChar) const
    [[nodiscard]]
    AStringView trimLeft(AChar symbol) const& {
        return view().trimLeft(symbol);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trimLeft(AChar symbol) const&& = delete;

    /// @copydoc AStringView::trimLeft(AStringView) const
    [[nodiscard]]
    AStringView trimLeft(AStringView symbols) const& {
        return view().trimLeft(symbols);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trimLeft(AStringView symbols) const&& = delete;

    /// @copydoc AStringView::trimRight(AChar) const
    [[nodiscard]]
    AStringView trimRight(AChar symbol) const& {
        return view().trimRight(symbol);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trimRight(AChar symbol) const&& = delete;

    /// @copydoc AStringView::trimRight(AStringView) const
    [[nodiscard]]
    AStringView trimRight(AStringView symbols) const& {
        return view().trimRight(symbols);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trimRight(AStringView symbols) const&& = delete;

    /// @copydoc AStringView::trim(AChar) const
    [[nodiscard]]
    AStringView trim(AChar symbol) const& {
        return view().trim(symbol);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trim(AChar symbol) const&& = delete;

    /// @copydoc AStringView::trim(AStringView) const
    [[nodiscard]]
    AStringView trim(AStringView symbols) const& {
        return view().trim(symbols);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AStringView trim(AStringView symbols) const&& = delete;

    AString restrictLength(size_t s, const AString& stringAtEnd) const;

    AString trimDoubleSpace() const noexcept;

    AString& operator=(const AString& other) {
        bytes() = other.bytes();
        return *this;
    }

    AString& operator=(AString&& other) noexcept {
        bytes() = std::move(other.bytes());
        other.clear(); // Windows moment
        return *this;
    }

    constexpr char first() const noexcept {
        if (empty()) return 0;
        return at(0);
    }

    constexpr char last() const noexcept {
        if (empty()) return 0;
        return at(size() - 1);
    }

    using super::append;

    AString& append(char c);

    AString& append(AChar c);

    AString& append(AStringView c) {
        append(c.bytes());
        return *this;
    }

    AString& operator<<(char c) noexcept
    {
        append(c);
        return *this;
    }

    AString& operator<<(AChar c) noexcept
    {
        append(c);
        return *this;
    }


    AString& operator+=(AChar c) noexcept
    {
        append(c);
        return *this;
    }

    using super::operator+=;

    AString& operator+=(AStringView other) {
        append(other);
        return *this;
    }

    AString uppercase() const {
        return view().uppercase();
    }

    AString lowercase() const {
        return view().lowercase();
    }

    AStringVector split(AStringView separator) const;

    AStringVector split(AChar separator) const;

    AString replacedAll(AStringView from, AStringView to) const {
        return view().replacedAll(from, to);
    }

    AString& replaceAll(AStringView from, AStringView to) {
        if (empty()) return *this;
        return (*this = replacedAll(from, to));
    }

    AString replacedAll(AChar from, AChar to) const {
        return view().replacedAll(from, to);
    }

    AString& replaceAll(AChar from, AChar to) {
        if (empty()) return *this;
        return (*this = replacedAll(from, to));
    }

    AString removedAll(AStringView seq) const {
        return view().removedAll(seq);
    }

    AString& removeAll(AStringView seq) {
        if (empty()) return *this;
        return (*this = removedAll(seq));
    }

    AString removedAll(AChar c) const {
        return view().removedAll(c);
    }

    AString& removeAll(AChar c) {
        if (empty()) return *this;
        return (*this = removedAll(c));
    }

    AString processEscapes() const;

    /**
     * @brief Resizes the string to the length of its null-terminated content while preserving capacity.
     * See also: `shrink_to_fit`.
     */
    void resizeToNullTerminator();

    bool contains(AStringView str) const noexcept {
        return view().contains(str);
    }

    bool contains(char c) const noexcept {
        return view().contains(c);
    }

    bool startsWith(AStringView prefix) const noexcept {
        return view().startsWith(prefix);
    }

    bool startsWith(char prefix) const noexcept {
        return view().startsWith(prefix);
    }

    bool endsWith(AStringView suffix) const noexcept {
        return view().endsWith(suffix);
    }

    bool endsWith(char prefix) const noexcept {
        return view().endsWith(prefix);
    }

    /**
     * @brief Converts the string to boolean value.
     * @return If the string equals to "true", true returned, false otherwise.
     */
    bool toBool() const {
        return view().toBool();
    }

    /**
     * @brief Converts the string to int value.
     * @return The string converted to an integer value using base 10. If the string starts with 0x or 0X, the base 16
     * used.
     *
     * If conversion to int is not possible, nullopt is returned.
     */
    AOptional<int32_t> toInt() const noexcept {
        return view().toInt();
    }

    /**
     * @brief Converts the string to long value.
     * @return The string converted to an integer value using base 10. If the string starts with 0x or 0X, the base 16
     * used.
     *
     * If conversion to long is not possible, nullopt is returned.
     */
    AOptional<int64_t> toLong() const noexcept {
        return view().toLong();
    }

    /**
     * @brief Converts the string to unsigned int value.
     * @return The string converted to an integer value using base 10. If the string starts with 0x or 0X, the base 16
     * used.
     *
     * If conversion to unsigned int is not possible, exception is thrown.
     */
    AOptional<uint32_t> toUInt() const noexcept {
        return view().toUInt();
    }

    /**
     * @brief Converts the string to unsigned long value.
     * @return The string converted to an integer value using base 10. If the string starts with 0x or 0X, the base 16
     * used.
     *
     * If conversion to unsigned long is not possible, exception is thrown.
     */
    AOptional<uint64_t> toULong() const noexcept {
        return view().toULong();
    }

    /**
     * @brief Converts the string to a float number.
     * @return The string converted to a float number.
     *
     * If conversion to int is not possible, nullopt is returned.
     */
    AOptional<float> toFloat() const noexcept {
        return view().toFloat();
    }

    /**
     * @brief Converts the string to a double number.
     * @return The string converted to a double number.
     *
     * If conversion to int is not possible, nullopt is returned.
     */
    AOptional<double> toDouble() const noexcept {
        return view().toDouble();
    }

    /**
     * @brief Returns the string converted to an int using base. Returns std::nullopt if the conversion fails.
     * See also: `toNumberOrException`.
     */
    AOptional<int> toNumber(aui::ranged_number<int, 2, 36> base) const noexcept {
        return view().toNumber(base);
    }

    int32_t toIntOrException() const {
        return view().toIntOrException();
    }

    int64_t toLongOrException() const {
        return view().toLongOrException();;
    }

    uint32_t toUIntOrException() const {
        return view().toUIntOrException();
    }

    uint64_t toULongOrException() const {
        return view().toULongOrException();
    }

    float toFloatOrException() const noexcept {
        return view().toFloatOrException();
    }

    double toDoubleOrException() const noexcept {
        return view().toDoubleOrException();
    }

    int toNumberOrException(aui::ranged_number<int, 2, 36> base = AStringView::TO_NUMBER_BASE_DEC) const {
        return view().toNumberOrException(base);
    }

    AUtf8View utf8() const& noexcept {
        return AUtf8View(view());
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AUtf8View utf8() const&& noexcept = delete;

    template<typename... Args>
    AString format(Args&&... args) const;
};

inline AString operator+(const AString& l, const AString& r) noexcept
{
    return static_cast<const std::string&>(l) + static_cast<const std::string&>(r);
}
inline AString operator+(const AString& l, const std::string& r) noexcept
{
    return static_cast<const std::string&>(l) + r;
}
inline AString operator+(const AString& l, char r) noexcept
{
    auto x = l;
    x.append(r);
    return x;
}
inline AString operator+(const AString& l, AChar r) noexcept
{
    auto x = l;
    x.append(r);
    return x;
}
inline AString operator+(const AString& one, const char* other) noexcept
{
    return one + AString(other);
}

inline AString operator+(const char* other, const AString& one) noexcept {
    return AString(other) + one;
}

inline AString operator+(char lhs, const AString& cs) noexcept
{
    AString s(lhs);
    s += cs;
    return s;
}

inline AString operator""_as(const char* str, size_t len)
{
    return {str};
}

constexpr AUtf8View::AUtf8View(AStringView s) noexcept : str(s) {}

inline std::ostream& operator<<(std::ostream& o, const AString& s)
{
    o << s.toStdString();
    return o;
}

template<>
struct std::hash<AString>
{
    size_t operator()(const AString& t) const noexcept
    {
        return std::hash<std::string>()(t);
    }
};

#if defined(FMT_VERSION) && (FMT_VERSION < 100000)
template <> struct fmt::detail::is_string<AString>: std::false_type {};
#endif

template <> struct fmt::formatter<AString>: fmt::formatter<std::string> {
    auto format(const AString& s, fmt::format_context& ctx) const {
        return fmt::formatter<std::string>::format(s.toStdString(), ctx);
    }
};

// gtest printer for AString
inline void PrintTo(const AString& s, std::ostream* stream) {
    *stream << s.toStdString();
}
