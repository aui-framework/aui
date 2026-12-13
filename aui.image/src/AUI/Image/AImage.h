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

//
// Created by alex2772 on 25.07.2018.
//

#pragma once

#include <AUI/Image/AImageView.h>

/**
 * @brief Owning image representation.
 * @ingroup image
 * @details
 * AImage owns a pixel buffer together with its size and [APixelFormat]. Everything that only reads pixels (size,
 * `get`, `cropped`, `convert`, ...) is inherited from [AImageView]; AImage adds the mutating operations `set`, `fill`,
 * `insert`, `mirrorVertically` and `visit`.
 *
 * Images are usually created by decoding a file with `fromUrl`, `fromFile` or `fromBuffer`; these return `nullptr` if
 * the data can't be decoded. See [image-loading].
 *
 * An empty image of a given size and format can be created directly:
 *
 * ```cpp
 * AImage image({64, 64}, APixelFormat::RGBA_BYTE);
 * image.fill(0xff0000_rgb);
 * image.set({10, 10}, 0x00ff00_rgb);
 * ```
 *
 * For pixel-level work see [image-processing].
 */
class API_AUI_IMAGE AImage : public AImageView {
private:
    class Cache;
    friend class ::Cache<AImage, Cache, AUrl>;
    friend class AImageLoaderRegistry;
    friend class AImageView;

    void setPixelAt(std::uint32_t index, glm::ivec4 color);

public:
    AImage() = default;

    // mData must point to our own buffer, not to the buffer of the image we copied from
    AImage(const AImage& other) : AImageView(other), mOwnedBuffer(other.mOwnedBuffer) { mData = mOwnedBuffer; }

    // the heap block changes owner, so mData stays valid
    AImage(AImage&&) noexcept = default;
    AImage& operator=(AImage&&) noexcept = default;

    explicit AImage(AImageView imageView) : AImage(imageView.buffer(), imageView.size(), imageView.format()) {}

    AImage(AByteBuffer buffer, glm::uvec2 size, APixelFormat format) : mOwnedBuffer(std::move(buffer)) {
        mSize = size;
        mFormat = format;
        mStride = bytesPerPixel() * width();
        mData = mOwnedBuffer;
    }

    AImage(glm::uvec2 size, APixelFormat format) {
        mSize = size;
        mFormat = format;
        mStride = bytesPerPixel() * width();
        allocate();
    }

    [[nodiscard]]
    AByteBuffer& modifiableBuffer() noexcept {
        return mOwnedBuffer;
    }

    template <AImageVisitor Visitor>
    auto visit(Visitor&& visitor);

    void set(glm::uvec2 position, Color c) noexcept;

    void insert(glm::uvec2 position, AImageView image);

    void fill(Color color);

    void mirrorVertically();

    // The base accessors are redeclared with ref-qualifiers: the rvalue overloads are deleted so that a view into a
    // temporary AImage (destroyed at the end of the full expression) does not compile.
    AByteBufferView buffer() const& noexcept { return AImageView::buffer(); }

    /// @brief Deleted for rvalues: the view would point into the buffer of a temporary destroyed at the end of the
    ///       expression.
    AByteBufferView buffer() const&& noexcept = delete;

    const char& rawDataAt(glm::uvec2 position) const& noexcept { return AImageView::rawDataAt(position); }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const char& rawDataAt(glm::uvec2 position) const&& noexcept = delete;

    [[nodiscard]]
    static _<AImage> fromUrl(const AUrl& url);

    [[nodiscard]]
    static _<AImage> fromFile(const APath& path);

    [[nodiscard]]
    static _<AImage> fromBuffer(AByteBufferView buffer);

private:
    AByteBuffer mOwnedBuffer;

    void allocate() {
        mOwnedBuffer.resize(width() * height() * bytesPerPixel());
        mData = mOwnedBuffer;
    }
};

/**
 * @brief Same as AImage but all universal AColor methods replaced with concrete specific AFormattedColor type thus
 * can be used by performance critical code.
 */
template <auto f>
class AFormattedImage : public AImage {
public:
    using Color = AFormattedColor<f>;
    static constexpr auto FORMAT = f;

    AFormattedImage() { mFormat = f; }

    AFormattedImage(AByteBuffer data, glm::uvec2 size) : AImage(std::move(data), size, f) {}
    AFormattedImage(glm::uvec2 size) : AImage(size, f) {}

    constexpr int format() const noexcept { return f; }

    [[nodiscard]]
    const Color& get(glm::uvec2 position) const& noexcept {
        return reinterpret_cast<const Color&>(rawDataAt(position));
    }

    /// @note Deleted for rvalues: the reference would point into a temporary destroyed at the end of the expression.
    const Color& get(glm::uvec2 position) const&& noexcept = delete;

    void set(glm::uvec2 position, Color color) noexcept { const_cast<Color&>(get(position)) = color; }

    void setWithPositionCheck(glm::uvec2 position, Color color) noexcept {
        if (glm::any(glm::greaterThanEqual(position, size()))) {
            return;
        }
        const_cast<Color&>(get(position)) = color;
    }

    [[nodiscard]]
    const Color* begin() const noexcept {
        return reinterpret_cast<const Color*>(AImageView::data());
    }

    [[nodiscard]]
    const Color* end() const noexcept {
        return reinterpret_cast<const Color*>(AImageView::data()) + (width() * height());
    }

    [[nodiscard]]
    Color* begin() noexcept {
        return reinterpret_cast<Color*>(AImage::modifiableBuffer().begin());
    }

    [[nodiscard]]
    Color* end() noexcept {
        return reinterpret_cast<Color*>(AImage::modifiableBuffer().end());
    }

    void fill(Color color) { std::fill(begin(), end(), color); }

    [[nodiscard]]
    Color averageColor() const noexcept {
        Color accumulator;
        aui::zero(accumulator);

        for (auto i = begin(); i != end(); ++i) {
            accumulator += *i;
        }

        return accumulator / (width() * height());
    }

    [[nodiscard]]
    AFormattedImageView<f> view() const& noexcept {
        return AFormattedImageView<f>(buffer(), size());
    }

    /// @note Deleted for rvalues: the view would point into a temporary destroyed at the end of the expression.
    AFormattedImageView<f> view() const&& noexcept = delete;
};

template <AImageVisitor Visitor>
auto AImage::visit(Visitor&& visitor) {
    return AImageView::visit([&](const auto& image) {
        static constexpr int format = std::decay_t<decltype(image)>::FORMAT;
        return visitor(const_cast<AFormattedImage<format>&>(reinterpret_cast<const AFormattedImage<format>&>(image)));
    });
}

template <auto /* APixelFormat::Value */ desiredFormat>
void AImageView::convert(aui::invocable<AFormattedImageView<desiredFormat>> auto&& consumer) const {
    if (format() == desiredFormat) {
        // easy path: format on runtime was matched with the desired one, so we pass it as it
        consumer(AFormattedImageView<desiredFormat>(buffer(), size()));
        return;
    }
    // hard path: need to convert
    AFormattedImage<desiredFormat> converted(size());

    // convert
    visit([&](const auto& source) {
        using source_image_t      = std::decay_t<decltype(source)>;
        static constexpr auto sourceFormat      = (APixelFormat::Value)source_image_t::FORMAT;
        std::transform(source.begin(), source.end(), converted.begin(), aui::pixel_format::convert<sourceFormat, desiredFormat>);
    });

    // pass to the consumer.
    consumer(converted.view());
}
