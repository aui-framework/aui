// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Common/AProperty.h>
#include <AUI/Platform/android/OSAndroid.h>
#include <AUI/Thread/AThread.h>

namespace {
AProperty<AAppearance>& preference() {
    static AProperty<AAppearance> value;
    return value;
}
}   // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_github_aui_android_Platform_appearanceChanged(JNIEnv*, jclass, jboolean dark, jfloat contrast) {
    auto publish = [dark, contrast] {
        preference() = AAppearance { dark ? AColorScheme::DARK : AColorScheme::LIGHT, contrast };
    };
    if (AThread::current() == AThread::main()) {
        publish();
    } else {
        AThread::main()->enqueue(publish);
    }
}

AAppearance aui::platform::systemAppearance() {
    static auto& value = []() -> auto& {
        com::github::aui::android::Platform::observeAppearance();
        return preference();
    }();
    return *value;
}
