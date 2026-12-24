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

#include "AUrl.h"

#include <functional>
#include <AUI/IO/AFileInputStream.h>

#include "AUI/Common/AMap.h"
#include "AUI/Util/ABuiltinFiles.h"


#include "AUI/Common/AByteBuffer.h"
#include "AUI/IO/AStringStream.h"
#include <AUI/Thread/AFuture.h>
#include <AUI/Thread/AThreadPool.h>
#include <mutex>

AUrl::AUrl(AString full) {
    auto posColon = full.find(':');
    if (posColon == AString::NPOS || posColon == 1 /* C:/Users/... */) {
        mPath = std::move(full);
        if (mPath.startsWith("./")) {
            mPath = mPath.substr(2);
        }
        mSchema = "file";
    } else {
        mSchema = full.substr(0, posColon);
        if (mSchema.empty()) {
            mSchema = "builtin";
            mPath = full.substr(posColon + 1);
        } else {
            mPath = full.substr(posColon + 3);
        }
    }
}

namespace {
template <typename Resolver>
using ResolverList = AVector<_<Resolver>>;

struct Resolvers {
    std::mutex mutex;
    AMap<AString, ResolverList<AUrl::Resolver>> sync = {
            {"builtin", {_new<AUrl::Resolver>([](const AUrl& u) {
                return ABuiltinFiles::open(u.path());
            })}},
            {"file",    {_new<AUrl::Resolver>([](const AUrl& u) {
                return std::make_unique<AFileInputStream>(u.path());
            })}},
            {"base64",  {_new<AUrl::Resolver>([](const AUrl& u) {
                auto decoded = AByteBuffer::fromBase64String(u.path());
                return std::make_unique<AStringStream>(std::string(decoded.data(), decoded.size()));
            })}},
    };
    AMap<AString, ResolverList<AUrl::AsyncResolver>> async;

    template <typename Resolver>
    ResolverList<Resolver> forSchema(const AMap<AString, ResolverList<Resolver>>& map, AStringView schema) {
        std::scoped_lock lock(mutex);
        if (auto set = map.contains(AString(schema))) {
            return set->second;
        }
        return {};
    }
};

Resolvers& resolvers() {
    static Resolvers storage;
    return storage;
}

using StreamFuture = AFuture<_<IInputStream>>;

StreamFuture resolveAsync(AUrl url, ResolverList<AUrl::AsyncResolver> callbacks) {
    if (callbacks.empty()) {
        return AThreadPool::global().async([url = std::move(url)] {
            return _<IInputStream>(url.open());
        });
    }
    auto resolver = std::move(callbacks.back());
    callbacks.pop_back();
    return StreamFuture::create([&](StreamFuture::Resolver result) {
        result.supplyFrom((*resolver)(url).then([
            url = std::move(url), callbacks = std::move(callbacks)
        ](const _<IInputStream>& stream) mutable {
            if (stream) {
                return StreamFuture::fromValue(stream);
            }
            return resolveAsync(std::move(url), std::move(callbacks));
        }));
    });
}
}

_unique<IInputStream> AUrl::open() const {
    const auto callbacks = resolvers().forSchema(resolvers().sync, mSchema);
    for (const auto& resolver : aui::reverse_iterator_wrap(callbacks)) {
        if (auto stream = (*resolver)(*this)) {
            return stream;
        }
    }
    throw AIOException("could not open url: " + full());
}

StreamFuture AUrl::openAsync() const {
    return resolveAsync(*this, resolvers().forSchema(resolvers().async, mSchema));
}

void AUrl::registerResolver(const AString& protocol, Resolver resolver) {
    std::scoped_lock lock(resolvers().mutex);
    resolvers().sync[protocol] << _new<Resolver>(std::move(resolver));
}

void AUrl::registerAsyncResolver(AString protocol, AsyncResolver resolver) {
    std::scoped_lock lock(resolvers().mutex);
    resolvers().async[std::move(protocol)] << _new<AsyncResolver>(std::move(resolver));
}
