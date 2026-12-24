#include "ISoundInputStream.h"
#include "AUI/Audio/Formats/wav/AWavSoundStream.h"
#include "AUI/Audio/Formats/ogg/AOggSoundStream.h"
#include "AUI/IO/AStrongByteBufferInputStream.h"
#include "AUI/IO/AFileInputStream.h"
#include "AUI/Audio/ABadFormatException.h"

namespace {

template <typename Open>
_<ISoundInputStream> decode(Open open, AStringView description) {
    try {
        return _new<AWavSoundStream>(open());
    } catch (const aui::audio::ABadFormatException&) {
    }

    try {
        return _new<AOggSoundStream>(open());
    } catch (const aui::audio::ABadFormatException&) {
    }

    throw aui::audio::ABadFormatException("{}: unsupported audio format"_format(description));
}
}

_<ISoundInputStream> ISoundInputStream::fromUrl(const AUrl& url) {
    return decode([&] { return Cache::get(url); }, url.full());
}

_<ISoundInputStream> ISoundInputStream::fromBuffer(aui::non_null<_<AByteBuffer>> buffer) {
    return decode([&]() -> _unique<IInputStream> {
        return std::make_unique<AStrongByteBufferInputStream>(buffer.value);
    }, "audio buffer");
}

AFuture<ISoundInputStream::Factory> ISoundInputStream::prepare(AUrl url) {
    return url.openAsync().then([](const _<IInputStream>& stream) {
        return AThreadPool::global().async([stream] {
            auto buffer = _new<AByteBuffer>(AByteBuffer::fromStream(*stream));
            return Factory([buffer = std::move(buffer)] { return fromBuffer(buffer); });
        });
    });
}

AFuture<_<ISoundInputStream>> ISoundInputStream::fromUrlAsync(AUrl url) {
    return prepare(std::move(url)).then([](const Factory& factory) { return factory(); });
}

ISoundInputStream::Cache& ISoundInputStream::Cache::inst() {
    static ISoundInputStream::Cache inst;
    return inst;
}

_unique<IInputStream> ISoundInputStream::Cache::get(const AUrl& key) {
    auto& cache = inst();
    {
        std::scoped_lock lock(cache.mMutex);
        if (auto c = cache.mEntries.contains(key)) {
            return std::make_unique<AStrongByteBufferInputStream>(c->second);
        }
    }
    auto stream = key.open();
    if (auto file = dynamic_cast<AFileInputStream*>(stream.get()); file && file->fileSize() < MAX_FILE_SIZE_TO_CACHE) {
        auto buffer = _new<AByteBuffer>(AByteBuffer::fromStream(*file));
        std::scoped_lock lock(cache.mMutex);
        cache.mEntries[key] = buffer;
        return std::make_unique<AStrongByteBufferInputStream>(std::move(buffer));
    }
    return stream;
}
