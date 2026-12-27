#pragma once

#include <AUI/Common/AObject.h>
#include <AUI/Common/ASignal.h>
#include <AUI/Url/AUrl.h>
#include <AUI/Audio/AAudioResampler.h>
#include <chrono>
#include <AUI/Audio/VolumeLevel.h>

/**
 * @brief Interface for audio playback.
 * @ingroup audio
 * @details
 * <!-- aui:experimental -->
 *
 * One IAudioPlayer plays one sound. Create it with `IAudioPlayer::fromUrl` or `IAudioPlayer::fromStream`; the returned
 * object is backed by the native audio API of the current platform.
 *
 * ```cpp
 * auto player = IAudioPlayer::fromUrl(":sound/click.ogg");
 * player->setVolume(128);
 * player->play();
 * ```
 *
 * Playback state is changed with `play`, `pause` and `stop`. Use `setLoop` to repeat the sound and `setVolume` to change
 * the volume (0 to 256, 256 is the original volume). The `finished` signal is emitted when the sound ends.
 *
 * Several players can play simultaneously; their output is mixed by [AAudioMixer].
 *
 * See [audio-playback] and [audio-custom-sources] for more.
 *
 * !!! warning
 *
 *     A player created from a stream can't be restarted after it has ended or has been stopped, and can't loop:
 *     restarting requires reopening the source, which is only possible when the player knows the url. Create a new
 *     player instead, or use `fromUrl`.
 */
class API_AUI_AUDIO IAudioPlayer: public AObject {
public:
    explicit IAudioPlayer(AUrl url);
    explicit IAudioPlayer(_<ISoundInputStream> stream);
    IAudioPlayer(AUrl url, ISoundInputStream::Factory factory, _<ISoundInputStream> stream);

    static _<IAudioPlayer> fromUrl(AUrl url);
    /**
     * @brief Loads audio asynchronously and creates a player on the calling thread.
     * @details The encoded source is kept for the lifetime of the player so that replay and looping need no further I/O.
     * Await the result or subscribe to it; blocking the calling thread would prevent player creation.
     */
    [[nodiscard]]
    static AFuture<_<IAudioPlayer>> fromUrlAsync(AUrl url);
    static _<IAudioPlayer> fromStream(_<ISoundInputStream> stream);

    /**
     * @brief Playback status depends on last called function among play(), pause(), stop().
     */
    enum class PlaybackStatus : int8_t {
        PLAYING,
        PAUSED,
        STOPPED
    };

    /**
     * @brief Starts audio playback, if playback was previously paused, it will continue from where it was paused.
     */
    void play();

    /**
     * @brief Pauses audio playback keeping playback progress.
     */
    void pause();

    /**
     * @brief Pauses audio playback without keeping playback progress.
     */
    void stop();

    /**
     * @return Current playback status.
     */
    PlaybackStatus playbackStatus() const noexcept {
        return mPlaybackStatus;
    }

    /**
     * @brief Get resampled stream for playback.
     */
    [[nodiscard]]
    AOptional<AAudioResampler>& resamplerStream() {
        return mResamplerStream;
    }

    /**
     * @brief Set loop flag, is loop flag is true then audio playback wouldn't be stopped after it ends and
     * sound stream would be rewind.
     * @param loop New loop flag
     */
    void setLoop(bool loop);

    /**
     * @return Current loop flag
     */
    [[nodiscard]]
    bool loop() const noexcept {
        return mLoop;
    }

    /**
     * @brief Set level of volume.
     * @param volume Integer number from 0 to 256 inclusively, works linear
     */
    void setVolume(aui::audio::VolumeLevel volume);

    /**
     * @brief Sets the time over which volume changes are smoothed.
     * @details
     * Volume changes are ramped linearly over this time to avoid clicks (zipper noise) when the volume is changed in
     * steps, e.g., by a fade timer. Zero applies volume changes instantly. Defaults to 40 ms.
     */
    void setVolumeSmoothing(std::chrono::milliseconds smoothing);

    /**
     * @return Current volume level.
     */
    [[nodiscard]]
    aui::audio::VolumeLevel volume() const noexcept {
        return mVolume;
    }

    /**
     * @brief Called By AAudioMixer when the playback is finished.
     * @details
     * See IAudioPlayer::finished for listening for this event.
     */
    void onFinished();

    const AOptional<AUrl>& url() const {
        return mUrl;
    }

    void rewind();

signals:
    /**
     * @brief On playback finished.
     */
    emits<> finished;

    /**
     * @brief On sound stream read.
     */
    emits<> read;

protected:
    bool isInitialized() const noexcept {
        return mResamplerStream != std::nullopt;
    }

    void initialize();

    void initializeIfNeeded() {
        if (!isInitialized()) {
            initialize();
        }
    }

    void reset();

private:
    aui::audio::VolumeLevel mVolume = aui::audio::VolumeLevel::MAX;
    std::chrono::milliseconds mVolumeSmoothing { 40 };
    AOptional<AUrl> mUrl;
    ISoundInputStream::Factory mSourceFactory;
    _<ISoundInputStream> mSourceStream;
    AOptional<AAudioResampler> mResamplerStream;
    PlaybackStatus mPlaybackStatus = PlaybackStatus::STOPPED;
    bool mLoop = false;

    virtual void playImpl() = 0;
    virtual void pauseImpl() = 0;
    virtual void stopImpl() = 0;

    virtual void onVolumeSet() { }
    virtual void onLoopSet() { }
};
