// SPDX-License-Identifier: MPL-2.0
#include <AUI/Thread/AFuture.h>
#include <AUI/Thread/AThread.h>

AFuture<int> awaitBoth(AFuture<int> first, AFuture<int> second) {
    const auto value = co_await std::move(first);
    co_return value + co_await std::move(second);
}

int main() {
    auto [first, resolver] = aui::impl::future::Access::pending<int>();
    auto result = awaitBoth(std::move(first), AFuture<int>::fromValue(22)).start();
    if (result.hasValue()) {
        return 1;
    }
    resolver.supplyValue(20);
    AThread::processMessages();
    return result.hasValue() && *result == 42 ? 0 : 1;
}
