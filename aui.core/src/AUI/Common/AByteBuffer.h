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

#include "AUI/Util/Assert.h"
#include "SharedPtr.h"

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <stdexcept>
#include <cassert>
#include "AUI/Core.h"
#include <AUI/Traits/serializable.h>
#include "AByteBufferView.h"


/**
 * @brief std::vector-like growing array for byte storage.
 * @ingroup core
 * @details
 * `AByteBuffer` holds raw binary data: file contents, network packets, compressed blobs. It is also an
 * [IOutputStream], so anything that can be written to a stream can be appended to it with `operator<<`.
 *
 * ## Conversions
 * ```cpp
 * AByteBuffer buffer = AByteBuffer::fromString("hello");     // bytes of the string, UTF-8
 * AString hex = buffer.toHexString();
 * AString base64 = buffer.toBase64String();
 * auto decoded = AByteBuffer::fromBase64String(base64);
 * AString text = AString::fromUtf8(decoded);
 * ```
 * <!-- aui:snippet aui.core/tests/Base64Test.cpp core_base64 -->
 *
 * ## Reading from streams
 * `AByteBuffer::fromStream` reads the stream to the end (or up to a size limit):
 * ```cpp
 * auto contents = AByteBuffer::fromStream(AFileInputStream("data.bin"));
 * ```
 *
 * ## Views
 * `slice()` and the implicit conversion to [AByteBufferView] give a non-owning window into the buffer. A view is
 * valid as long as the buffer is not resized or destroyed.
 *
 * Compression helpers (`aui::zlib::compress` and `aui::zlib::decompress`) accept views and write into a buffer.
 *
 * ## Memory from C
 * The storage is allocated with `std::malloc`, so a block from a C API (or from `_malloc` called by JavaScript in the
 * Emscripten build) becomes a buffer without a copy:
 * ```cpp
 * auto buffer = AByteBuffer::adopt({ static_cast<std::byte*>(std::malloc(size)), size });
 * ```
 */
class API_AUI_CORE AByteBuffer final: public IOutputStream {
private:
    char* mBuffer = nullptr;
    size_t mCapacity = 0;
    size_t mSize = 0;

public:
    using iterator = char*;

    AByteBuffer();
    AByteBuffer(const char* buffer, size_t size);
    explicit AByteBuffer(size_t initialCapacity);
    AByteBuffer(const unsigned char* buffer, size_t size);
    AByteBuffer(AByteBufferView other) {
        reserve(other.size());
        memcpy(mBuffer, other.data(), other.size());
        mSize = other.size();
    }

    AByteBuffer(const AByteBuffer& other): AByteBuffer(AByteBufferView(other)) {}
    AByteBuffer(AByteBuffer&& other) noexcept;

    /**
     * @brief Takes the ownership of a block allocated by `std::malloc` (`_malloc` in JavaScript), without a copy.
     * @details
     * The block is the payload: `size()` and `capacity()` are its length. The buffer frees it with `std::free`.
     */
    [[nodiscard]]
    static AByteBuffer adopt(std::span<std::byte> allocatedByMalloc) noexcept {
        AByteBuffer result;
        result.mBuffer = reinterpret_cast<char*>(allocatedByMalloc.data());
        result.mCapacity = result.mSize = allocatedByMalloc.size();
        return result;
    }

    ~AByteBuffer() override;

    void write(const char* src, size_t size) override;


    /**
     * @brief Returns a view of `[offset, offset + size)` bytes of the buffer.
     * @note The returned [AByteBufferView] refers into this buffer. The rvalue overloads are deleted: called on a
     *       temporary `AByteBuffer`, the view would dangle. Store the buffer in a named variable, or copy within the
     *       same expression.
     */
    [[nodiscard]]
    AByteBufferView slice(std::size_t offset, std::size_t size) const& {
        return operator AByteBufferView().slice(offset, size);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AByteBufferView slice(std::size_t offset, std::size_t size) const&& = delete;

    /**
     * @brief Returns a view of `[offset, size())` bytes of the buffer.
     */
    [[nodiscard]]
    AByteBufferView slice(std::size_t offset /* to end */) const& {
        return operator AByteBufferView().slice(offset);
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AByteBufferView slice(std::size_t offset /* to end */) const&& = delete;

    /**
     * Reads exact <code>size</code> bytes from <code>stream</code>.
     * @param stream
     * @param size
     */
    void write(IInputStream& stream, size_t size);

    operator AByteBufferView() const noexcept {
        return { mBuffer, mSize };
    }

    void clear() {
        std::free(mBuffer);
        mBuffer = nullptr;
        mSize = mCapacity = 0;
    }

    /**
     * @brief Resizes internal buffer.
     */
    void reserve(size_t size);

    /**
     * @brief Increases internal buffer.
     */
    void increaseInternalBuffer(size_t size) {
        reserve(mCapacity + size);
    }

    /**
     * @brief If <code>getReserved() - getSize()</code> is less than <code>size</code> increases internal buffer size
     *        enough to store <code>size</code> bytes.
     */
    void grow(size_t size) {
        auto availableToWrite = getAvailableToWrite();
        if (availableToWrite < size) {
            increaseInternalBuffer((glm::max)(getReserved() * 2, size_t(size - availableToWrite)));
        }
    }

    /**
     * @return delta between internal buffer size and payload size.
     */
    size_t getAvailableToWrite() const {
        return getReserved() - getSize();
    }


    /**
     * @return Internal buffer.
     */
    char* data() const
    {
        return mBuffer;
    }

    /**
     * @brief Gets value of specified type by byte index relative to the beginning of internal buffer.
     * @tparam T data type
     * @param byteIndex byte offset realtive to the beginning of internal buffer
     * @return data
     */
    template <typename T>
    T& at(size_t byteIndex) &
    {
        return *reinterpret_cast<T*>(mBuffer + byteIndex);
    }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    template <typename T>
    T& at(size_t byteIndex) && = delete;


    /**
     * @brief Gets value of specified type by byte index relative to the beginning of internal buffer.
     * @tparam T data type
     * @param byteIndex byte offset realtive to the beginning of internal buffer
     * @return data
     */
    template <typename T>
    const T& at(size_t byteIndex) const&
    {
        return *reinterpret_cast<T*>(mBuffer + byteIndex);
    }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    template <typename T>
    const T& at(size_t byteIndex) const&& = delete;

    /**
     * Forces new size of the buffer.
     * <dl>
     *  <dt><b>Sneaky assert:</b></dt>
     *  <dd>
     *      Assert fails when new size is greater that reserved buffer size. Use <code>AByteBuffer::resize</code> to
     *      avoid this.
     *  </dd>
     * </dl>
     * @param s new size of the payload
     */
    void setSize(size_t s) {
        AUI_ASSERTX(s <= mCapacity, "size cannot be greater than reserved buffer size; did you mean AByteBuffer::resize?");
        mSize = s;
    }
    /**
     * Forces new size of the buffer.
     * <dl>
     *  <dt><b>Sneaky assert:</b></dt>
     *  <dd>
     *      Assert fails when new size is greater that reserved buffer size. Use <code>AByteBuffer::resize</code> to
     *      avoid this.
     *  </dd>
     * </dl>
     * @param s new size of the payload
     */
    void increaseSize(size_t s) {
        mSize += s;
        AUI_ASSERTX(mSize <= mCapacity, "size cannot be greater than reserved buffer size; did you mean AByteBuffer::resize?");
    }

    /**
     * Resizes the buffer keeping it's contents. When reserved buffer size is less than the new size, buffer is
     * reallocated with new size.
     * @param s new size of the payload
     */
    void resize(size_t s) {
        if (mCapacity < s) {
            reserve(s);
        }
        mSize = s;
    }

    /**
     * Resizes the buffer WITHOUT keeping it's contents. When reserved buffer size is differs from the new size, buffer is
     * reallocated with new size.
     * @param s new size of the payload
     */
    void reallocate(size_t s) {
        if (mCapacity != s) {
            std::free(mBuffer);
            mBuffer = nullptr;
            mCapacity = 0;
            if (s != 0) {
                mBuffer = static_cast<char*>(std::malloc(s));
                if (!mBuffer) {
                    throw std::bad_alloc();
                }
            }
            mCapacity = s;
        }
        mSize = s;
    }

    /**
     * @return size of payload (valid data)
     */
    size_t getSize() const noexcept {
        return mSize;
    }

    /**
     * @return true if size == 0
     */
    bool empty() const noexcept {
        return mSize == 0;
    }

    /**
     * @return size of payload (valid data)
     */
    size_t size() const noexcept {
        return mSize;
    }

    /**
     * @return size of whole buffer (including possibly invalid data)
     */
    size_t capacity() const noexcept {
        return mCapacity;
    }

    /**
     * @return size of internal buffer. Must be greater that getSize()
     */
    size_t getReserved() const noexcept {
        return mCapacity;
    }

    AByteBuffer& operator=(AByteBuffer&& other) noexcept {
        if (&other == this) {
            return *this;
        }

        std::free(mBuffer);
        mBuffer = other.mBuffer;
        mCapacity = other.mCapacity;
        mSize = other.mSize;

        other.mBuffer = nullptr;
        other.mCapacity = 0;
        other.mSize = 0;

        return *this;
    }
    AByteBuffer& operator=(const AByteBuffer& other) {
        if (&other == this) {
            return *this;
        }

        if (mCapacity < other.size()) {
            reallocate(other.size());
        }
        std::memcpy(mBuffer, other.data(), other.size());
        mSize = other.mSize;

        return *this;
    }

    bool operator==(const AByteBuffer& r) const;
    bool operator!=(const AByteBuffer& r) const;

    char* begin()
    {
        return mBuffer;
    }
    char* end()
    {
        return mBuffer + mSize;
    }
    char* endReserved()
    {
        return mBuffer + mCapacity;
    }
    const char* begin() const
    {
        return mBuffer;
    }
    const char* end() const
    {
        return mBuffer + mSize;
    }


    template<typename T>
    T as() const {
        return AByteBufferView(*this).template as<T>();
    }

    [[nodiscard]]
    AString toHexString() const {
        return AByteBufferView(*this).toHexString();
    }

    [[nodiscard]]
    AString toBase64String() const {
        return AByteBufferView(*this).toBase64String();
    }

    iterator erase(iterator begin, iterator end) noexcept {
        AUI_ASSERT(ownsIterator(begin));
        AUI_ASSERT(ownsIterator(end));
        std::memmove(begin, end, std::distance(end, AByteBuffer::end()));
        setSize(size() - std::distance(begin, end));
        return begin;
    }

    [[nodiscard]]
    bool ownsIterator(iterator i) const noexcept {
        return i >= begin() && i <= end();
    }

    static AByteBuffer fromStream(aui::no_escape<IInputStream> is);
    static AByteBuffer fromStream(aui::no_escape<IInputStream> is, size_t sizeRestriction);

    static AByteBuffer fromString(AStringView string);
    static AByteBuffer fromHexString(AStringView string);
    static AByteBuffer fromBase64String(AStringView encodedString);
};

API_AUI_CORE std::ostream& operator<<(std::ostream& o, AByteBufferView buffer);

template<>
struct ASerializable<AByteBuffer> {
    static void write(IOutputStream& os, const AByteBuffer& value) {
        os.write(value.data(), value.size());
    }
};