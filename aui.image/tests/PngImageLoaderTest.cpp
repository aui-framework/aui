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

#include <gtest/gtest.h>
#include <AUI/Common/AException.h>
#include <AUI/Image/AImage.h>
#include <AUI/Image/png/PngImageLoader.h>
#include <cstring>
#include <memory>
#if !AUI_PLATFORM_WIN || defined(AUI_STATIC)
// Applications link against the stb_image copy inside aui.image; on Windows it is exported only by static builds.
#define AUI_IMAGE_TEST_STB 1
#include "../3rdparty/stb_image.h"
#endif
#if AUI_PLATFORM_LINUX && AUI_ENABLE_DEATH_TESTS
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace {
struct PngSample {
    const char* name;
    const char* encoded;
    const char* rgba;
    unsigned width;
    unsigned height = 1;
};

// Hand-defined PNG scanlines, encoded with zlib and PNG chunk CRCs. No external files or image codec is needed.
// Grayscale and palette inputs have always been exposed as RGBA8 by AUI, not as one/two-channel images.
// Decoding preserves stb's raw samples: ignore gAMA and truncate 16-bit components to their high byte.
const PngSample SAMPLES[] = {
    { "rgb",
      "89504e470d0a1a0a0000000d49484452000000020000000108020000007b40e8dd0000000f49444154789c636074f8df"
      "a0c00e00071001e84fdb01f90000000049454e44ae426082",
      "0140ffff802007ff", 2 },
    { "rgba",
      "89504e470d0a1a0a0000000d4948445200000002000000010806000000f4227f8a0000001149444154789c636074f8cf"
      "d0a0c05e0f000ab802673d541a790000000049454e44ae426082",
      "0140ff008020077f", 2 },
    { "gray",
      "89504e470d0a1a0a0000000d4948445200000002000000010800000000d14920560000000b49444154789c63103f0000"
      "00f100d8882fff630000000049454e44ae426082",
      "171717ffc0c0c0ff", 2 },
    { "grayAlpha",
      "89504e470d0a1a0a0000000d49484452000000020000000108040000005e2bb7010000000d49444154789c6310673850"
      "0f0002600157972e56250000000049454e44ae426082",
      "17171700c0c0c07f", 2 },
    { "gray1",
      "89504e470d0a1a0a0000000d4948445200000004000000010100000000d14732600000000a49444154789c6308000000"
      "520051f721d9b70000000049454e44ae426082",
      "000000ffffffffff000000ffffffffff", 4 },
    { "palette",
      "89504e470d0a1a0a0000000d4948445200000002000000010803000000c3fc8fb800000006504c54450140ff80200702"
      "189e530000000274524e53007fb629a1950000000b49444154789c636060040000040002bf7a3f4a0000000049454e44"
      "ae426082",
      "0140ff008020077f", 2 },
    { "rgbTransparent",
      "89504e470d0a1a0a0000000d49484452000000020000000108020000007b40e8dd0000000674524e530001004000ff0e"
      "5e4c6c0000000f49444154789c636074f8dfa0c00e00071001e84fdb01f90000000049454e44ae426082",
      "0140ff00802007ff", 2 },
    { "grayTransparent",
      "89504e470d0a1a0a0000000d4948445200000002000000010800000000d14920560000000274524e530017f54048ff00"
      "00000b49444154789c63103f000000f100d8882fff630000000049454e44ae426082",
      "17171700c0c0c0ff", 2 },
    { "rgba16",
      "89504e470d0a1a0a0000000d4948445200000004000000011006000000a9acd38e0000001d49444154789c1dc8b10d00"
      "000803a07ab9a7636cd8483c268f2ddae100104c1270446413210000000049454e44ae426082",
      "000000ff010101ff7f7f7fffffffffff", 4 },
    { "rgb16",
      "89504e470d0a1a0a0000000d49484452000000020000000110020000002bd0349e0000001549444154789c6360607070"
      "f8ffbfa14141819d1d001a3303cd75ed20990000000049454e44ae426082",
      "0040ffff802007ff", 2 },
    { "gray16",
      "89504e470d0a1a0a0000000d494844520000000200000001100000000081d9fc150000000d49444154789c6310173f70"
      "000002e601af057d0abc0000000049454e44ae426082",
      "171717ffc0c0c0ff", 2 },
    { "grayAlpha16",
      "89504e470d0a1a0a0000000d49484452000000020000000110040000000ebb6b420000001149444154789c6310176760"
      "3870a0be1e00081f02ad3eb03fa10000000049454e44ae426082",
      "17171700c0c0c07f", 2 },
    { "linearGamma",
      "89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000467414d41000186a031e896"
      "5f0000000d49444154789c63706838500f0004840200ccd22db00000000049454e44ae426082",
      "4080c07f", 1 },
    { "interlaced",
      "89504e470d0a1a0a0000000d4948445200000003000000030806000001212f85290000003249444154789c636064626660"
      "a864b2b76360acb2df555955fd83c19649519ec1b62af62603a39d62acad9d7d4da55dec6c00c30d0ae7e7a068ee00000000"
      "49454e44ae426082",
      "010203003d02211f79023f3e013e215d3d3e3f7c793e5d9b017a3fba3d7a5dd9797a7bf8", 3, 3 },
    { "rgb16Transparent",
      "89504e470d0a1a0a0000000d4948445200000003000000011002000000c4125fa00000000674524e5312ff340056ab"
      "38708cc90000001b49444154789c6310fa6fc210b65a88c1e47f18839089c9d9b0f70037b2066e2d35990f00000000"
      "49454e44ae426082",
      "12345600123456ff123456ff", 3 },
};

void expectPixels(const AImage& image, const char* hex) {
    const auto expected = AByteBuffer::fromHexString(hex);
    ASSERT_EQ(image.format(), APixelFormat::RGBA_BYTE);
    ASSERT_EQ(image.buffer().size(), expected.size());
    EXPECT_EQ(std::memcmp(image.data(), expected.data(), expected.size()), 0);
}

class PngImageLoaderFormats : public testing::TestWithParam<PngSample> {};

TEST_P(PngImageLoaderFormats, DecodeToRgba8) {
    const auto& sample = GetParam();
    const auto encoded = AByteBuffer::fromHexString(sample.encoded);
    auto image = AImage::fromBuffer(encoded);
    ASSERT_NE(image, nullptr);
    EXPECT_EQ(image->size(), (glm::uvec2 { sample.width, sample.height }));
    expectPixels(*image, sample.rgba);
}

INSTANTIATE_TEST_SUITE_P(Png, PngImageLoaderFormats, testing::ValuesIn(SAMPLES), [](const auto& info) {
    return info.param.name;
});

#if AUI_IMAGE_TEST_STB
class StbPngFormats : public testing::TestWithParam<PngSample> {};

TEST_P(StbPngFormats, DecodeToRgba8) {
    const auto& sample = GetParam();
    const auto encoded = AByteBuffer::fromHexString(sample.encoded);
    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(encoded.data()), static_cast<int>(encoded.size()), &width, &height,
            &channels, 4),
        stbi_image_free);
    ASSERT_NE(pixels, nullptr) << stbi_failure_reason();
    EXPECT_EQ((glm::uvec2 { width, height }), (glm::uvec2 { sample.width, sample.height }));
    const auto expected = AByteBuffer::fromHexString(sample.rgba);
    ASSERT_EQ(static_cast<size_t>(width) * height * 4, expected.size());
    EXPECT_EQ(std::memcmp(pixels.get(), expected.data(), expected.size()), 0);
}

INSTANTIATE_TEST_SUITE_P(Png, StbPngFormats, testing::ValuesIn(SAMPLES), [](const auto& info) {
    return info.param.name;
});
#endif
}   // namespace

TEST(PngImageLoader, RoundTripsByteFormats) {
    struct Sample {
        APixelFormat format;
        const char* pixels;
        const char* rgba;
    };
    const Sample samples[] = {
        { APixelFormat::R | APixelFormat::BYTE, "17c0", "171717ffc0c0c0ff" },
        { APixelFormat::RG | APixelFormat::BYTE, "1700c07f", "17171700c0c0c07f" },
        { APixelFormat::RGB_BYTE, "0140ff802007", "0140ffff802007ff" },
        { APixelFormat::RGBA_BYTE, "0140ff008020077f", "0140ff008020077f" },
        { APixelFormat::BGRA | APixelFormat::BYTE, "ff4001000720807f", "0140ff008020077f" },
        { APixelFormat::ARGB | APixelFormat::BYTE, "000140ff7f802007", "0140ff008020077f" },
    };
    for (const auto& sample : samples) {
        SCOPED_TRACE(static_cast<unsigned>(sample.format));
        const auto pixels = AByteBuffer::fromHexString(sample.pixels);
        const AImageView view(pixels, { 2, 1 }, sample.format);
        AByteBuffer encoded;
        PngImageLoader::save(encoded, view);
        auto decoded = AImage::fromBuffer(encoded);
        ASSERT_NE(decoded, nullptr);
        EXPECT_EQ(decoded->size(), view.size());
        expectPixels(*decoded, sample.rgba);
    }
}

TEST(PngImageLoader, SavesPaddedRows) {
    const auto pixels = AByteBuffer::fromHexString("0140ff802007deadbeefc0ff01020304deadbeef");
    const AImageView view(pixels, 10, { 2, 2 }, APixelFormat::RGB_BYTE);
    AByteBuffer encoded;
    PngImageLoader::save(encoded, view);
    auto decoded = AImage::fromBuffer(encoded);
    ASSERT_NE(decoded, nullptr);
    EXPECT_EQ(decoded->size(), view.size());
    expectPixels(*decoded, "0140ffff802007ffc0ff01ff020304ff");
}

TEST(PngImageLoader, RejectsTruncatedInput) {
    const auto encoded = AByteBuffer::fromHexString(SAMPLES[0].encoded);
    // Fail while reading the header, compressed rows, or trailing IEND chunk.
    const size_t lengths[] = { 8, 24, 36, 42, 48, encoded.size() - 12, encoded.size() - 1 };
    for (const size_t length : lengths) {
        SCOPED_TRACE(length);
        EXPECT_EQ(AImage::fromBuffer(encoded.slice(0, length)), nullptr);
    }
}

TEST(PngImageLoader, RejectsCorruptInput) {
    const auto valid = AByteBuffer::fromHexString(SAMPLES[0].encoded);
    // Corrupt IHDR data/CRC, IDAT data, or the IEND CRC.
    const size_t offsets[] = { 16, 29, 41, 48, valid.size() - 1 };
    for (const size_t offset : offsets) {
        auto encoded = valid;
        encoded.data()[offset] ^= 0xff;
        SCOPED_TRACE(offset);
        EXPECT_EQ(AImage::fromBuffer(encoded), nullptr);
    }
}

TEST(PngImageLoader, RejectsUnsupportedSaveFormat) {
    const AImage image({ 1, 1 }, APixelFormat::RGBA_FLOAT);
    AByteBuffer encoded;
    EXPECT_THROW(PngImageLoader::save(encoded, image), AException);
    EXPECT_TRUE(encoded.empty());
}

TEST(PngImageLoader, ReportsEncodingFailure) {
    const AImage image({ 0, 0 }, APixelFormat::RGBA_BYTE);
    AByteBuffer encoded;
    EXPECT_THROW(PngImageLoader::save(encoded, image), AException);
    EXPECT_TRUE(encoded.empty());
}

TEST(PngImageLoader, PropagatesOutputFailure) {
    struct RejectingOutput : IOutputStream {
        void write(const char*, size_t) override { throw AException("output unavailable"); }
    } output;
    AImage image({ 1, 1 }, APixelFormat::RGBA_BYTE);
    image.fill(AColor::RED);
    EXPECT_THROW(PngImageLoader::save(output, image), AException);
}

#if AUI_PLATFORM_LINUX && AUI_ENABLE_DEATH_TESTS
TEST(PngImageLoaderDeathTest, RejectsOversizedLayoutsBeforeAllocating) {
    ::testing::FLAGS_gtest_death_test_style = "threadsafe";
    ASSERT_EXIT(
        ([] {
            // Only this subprocess is limited. Leave room above its existing mappings for ordinary decoder state.
            std::ifstream statm("/proc/self/statm");
            rlim_t pages = 0;
            const auto pageSize = sysconf(_SC_PAGESIZE);
            struct rlimit limit {};
            if (!(statm >> pages) || pageSize <= 0 || getrlimit(RLIMIT_AS, &limit) != 0) {
                std::_Exit(2);
            }
            limit.rlim_cur = std::min(limit.rlim_cur, pages * pageSize + 64U * 1024U * 1024U);
            if (setrlimit(RLIMIT_AS, &limit) != 0) {
                std::_Exit(3);
            }

            // CRC-valid headers followed by truncated rows: square, source-channel, 16-bit workspace,
            // expanded grayscale output, and individual-dimension limits.
            const char* samples[] = {
                "89504e470d0a1a0a0000000d49484452000f4240000f424008060000005c6d387d"
                "0000000249444154789c62a4912b",
                "89504e470d0a1a0a0000000d4948445200001000000100010806000000928b6be2"
                "0000000249444154789c62a4912b",
                "89504e470d0a1a0a0000000d4948445200004000000040001002000000763a5b90"
                "0000000249444154789c62a4912b",
                "89504e470d0a1a0a0000000d49484452000080000000400008000000002d0a6328"
                "0000000249444154789c62a4912b",
                "89504e470d0a1a0a0000000d4948445201000001000000010806000000c2831d0c"
                "0000000249444154789c62a4912b",
            };
            PngImageLoader loader;
            for (const auto* hex : samples) {
                const auto encoded = AByteBuffer::fromHexString(hex);
                try {
                    if (loader.getRasterImage(encoded)) {
                        std::_Exit(4);
                    }
                } catch (const std::bad_alloc&) {
                    std::_Exit(5);
                }
            }
            std::_Exit(0);
        }()),
        ::testing::ExitedWithCode(0), "");
}
#endif
