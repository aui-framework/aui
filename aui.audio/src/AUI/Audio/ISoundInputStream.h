#pragma once

#include "AUI/IO/IInputStream.h"
#include "AUI/Audio/AAudioFormat.h"
#include "AUI/Util/Cache.h"
#include <AUI/Thread/AFuture.h>
#include <functional>
#include <mutex>

class AUrl;

/**
 * @brief Base interface for representing sound input streams of different formats
 * @ingroup audio
 * @details
 * <!-- aui:experimental -->
 *
 * An ISoundInputStream is an [IInputStream] of raw PCM samples plus a description of them (`info`). Implement it to
 * feed [IAudioPlayer] with generated or custom decoded audio, see [audio-custom-sources].
 *
 * `ISoundInputStream::fromUrl` opens a url and picks a decoder (WAV, then Ogg Vorbis). It throws
 * `aui::audio::ABadFormatException` if neither fits. Small local files (up to 100 KiB) are cached in memory.
 */
class API_AUI_AUDIO ISoundInputStream: public IInputStream {
public:
    using Factory = std::function<_<ISoundInputStream>()>;

    static _<ISoundInputStream> fromUrl(const AUrl& url);

    /** @brief Opens a decoder on a shared buffer of encoded audio. Each call starts at the beginning. */
    static _<ISoundInputStream> fromBuffer(aui::non_null<_<AByteBuffer>> buffer);

    /**
     * @brief Loads encoded audio asynchronously and returns a factory for new decoders of it.
     * @details The factory owns the encoded data. Its calls do not access the URL again, making it suitable for looping
     * playback and for resources served by async URL resolvers. Format detection takes place when the factory is called.
     */
    [[nodiscard]]
    static AFuture<Factory> prepare(AUrl url);

    /** @brief Opens an audio stream asynchronously, including reading the encoded source and initializing its decoder. */
    [[nodiscard]]
    static AFuture<_<ISoundInputStream>> fromUrlAsync(AUrl url);

    /**
     * @brief Get general info about sound stream
     * @return AAudioFormat containing info about sound stream
     */
    virtual AAudioFormat info() = 0;

private:
    static constexpr size_t MAX_FILE_SIZE_TO_CACHE = 100 /* kb */ * 1024;
    class Cache {
    public:
        static Cache& inst();

        static _unique<IInputStream> get(const AUrl& key);

    private:
        std::mutex mMutex;
        AMap<AUrl, _<AByteBuffer>> mEntries;
    };
};
