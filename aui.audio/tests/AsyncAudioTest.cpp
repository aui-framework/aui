#include <gtest/gtest.h>
#include <AUI/Audio/IAudioPlayer.h>
#include <AUI/IO/AStrongByteBufferInputStream.h>
#include <AUI/Thread/AFuture.h>
#include <array>

namespace {

_<AByteBuffer> wave() {
    // Two 16-bit mono samples at 44.1 kHz.
    constexpr std::array<unsigned char, 48> bytes {
        'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
        0x44, 0xac, 0, 0, 0x88, 0x58, 1, 0, 2, 0, 16, 0,
        'd', 'a', 't', 'a', 4, 0, 0, 0, 1, 2, 3, 4,
    };
    return _new<AByteBuffer>(bytes.data(), bytes.size());
}

struct Source {
    AUrl url;
    _<std::atomic_int> opens;
};

Source registerSource(AString protocol) {
    auto opens = _new<std::atomic_int>(0);
    AUrl::registerAsyncResolver(protocol, [opens](AUrl) {
        ++*opens;
        return AFuture<_<IInputStream>>::fromValue(_new<AStrongByteBufferInputStream>(wave()));
    });
    return { AUrl(std::move(protocol), "test.wav"), std::move(opens) };
}

}

TEST(AsyncAudio, PreparedSourceCanOpenIndependentDecoders) {
    const auto source = registerSource("audio-test-factory");
    auto factory = ISoundInputStream::prepare(source.url).get();
    auto first = factory();
    auto second = factory();
    EXPECT_EQ(first->info().sampleRate, 44'100);
    EXPECT_EQ(first->info().channelCount, AChannelFormat::MONO);
    std::array<char, 2> samples {};
    ASSERT_EQ(first->read(samples.data(), samples.size()), samples.size());
    EXPECT_EQ(samples, (std::array<char, 2> { 1, 2 }));
    ASSERT_EQ(first->read(samples.data(), samples.size()), samples.size());
    EXPECT_EQ(samples, (std::array<char, 2> { 3, 4 }));
    ASSERT_EQ(second->read(samples.data(), samples.size()), samples.size());
    EXPECT_EQ(samples, (std::array<char, 2> { 1, 2 }));
    EXPECT_EQ(source.opens->load(), 1);
}

TEST(AsyncAudio, InvalidSourceFailsFuture) {
    AUrl::registerAsyncResolver("audio-test-invalid", [](AUrl) {
        return AFuture<_<IInputStream>>::fromValue(_new<AStrongByteBufferInputStream>(AByteBuffer::fromString("invalid")));
    });
    EXPECT_THROW(ISoundInputStream::fromUrlAsync("audio-test-invalid://test").get(), AInvocationTargetException);
}

TEST(AsyncAudio, PlayerRewindsWithoutReopeningUrl) {
    const auto source = registerSource("audio-test-player");
    auto player = IAudioPlayer::fromUrlAsync(source.url);
    // Player construction is delivered to the requesting thread.
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!player.hasResult() && std::chrono::steady_clock::now() < deadline) {
        AThread::processMessages();
        AThread::sleep(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(player.hasResult());
    auto ready = player.get();
    EXPECT_EQ(ready->getThread(), AThread::current());
    EXPECT_TRUE(ready->resamplerStream());
    ready->rewind();
    ready->rewind();
    EXPECT_TRUE(ready->resamplerStream());
    EXPECT_EQ(source.opens->load(), 1);
}
