// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Common/AProperty.h>
#include <AUI/Thread/AThread.h>
#include <windows.h>

namespace {
constexpr auto PERSONALIZE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

AAppearance readAppearance() {
    HIGHCONTRASTW contrast { sizeof(HIGHCONTRASTW) };
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) {
        const auto color = GetSysColor(COLOR_WINDOW);
        const auto light = 299 * GetRValue(color) + 587 * GetGValue(color) + 114 * GetBValue(color) >= 128000;
        return { light ? AColorScheme::LIGHT : AColorScheme::DARK, 1.f };
    }
    DWORD light = 1;
    DWORD size = sizeof(light);
    if (RegGetValueW(HKEY_CURRENT_USER, PERSONALIZE, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size)) {
        return {};
    }
    return { light ? AColorScheme::LIGHT : AColorScheme::DARK };
}

// Register on the UI thread. Each notification consumes one registration.
struct RegistryWatch {
    struct CloseWait {
        void operator()(HANDLE wait) const { UnregisterWaitEx(wait, INVALID_HANDLE_VALUE); }
    };

    std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> key { nullptr, RegCloseKey };
    std::unique_ptr<void, decltype(&CloseHandle)> event { CreateEventW(nullptr, FALSE, FALSE, nullptr), CloseHandle };
    const _<AAbstractThread> thread = AThread::main();
    std::function<void()> changed;
    std::unique_ptr<void, CloseWait> wait;

    void arm() const {
        RegNotifyChangeKeyValue(key.get(), FALSE, REG_NOTIFY_CHANGE_LAST_SET, event.get(), TRUE);
    }

    static void CALLBACK notify(void* context, BOOLEAN) {
        auto& self = *static_cast<RegistryWatch*>(context);
        self.thread->enqueue(self.changed);
    }

    void start(const wchar_t* path, std::function<void()> callback) {
        HKEY opened;
        if (!event || RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_NOTIFY, &opened) != ERROR_SUCCESS) {
            return;
        }
        key.reset(opened);
        changed = std::move(callback);
        HANDLE registration;
        if (RegisterWaitForSingleObject(&registration, event.get(), notify, this, INFINITE, WT_EXECUTEDEFAULT)) {
            wait.reset(registration);
            arm();
        }
    }
};

struct Monitor {
    AProperty<AAppearance> value;
    RegistryWatch theme;
    RegistryWatch contrast;
};
}   // namespace

AAppearance aui::platform::systemAppearance() {
    static const auto monitor = [] {
        auto result = std::make_shared<Monitor>();
        auto watch = [weak = std::weak_ptr(result)](RegistryWatch& key, const wchar_t* path) {
            key.start(path, [weak, &key] {
                if (auto monitor = weak.lock()) {
                    key.arm();
                    monitor->value = readAppearance();
                }
            });
        };
        watch(result->theme, PERSONALIZE);
        watch(result->contrast, L"Control Panel\\Accessibility\\HighContrast");
        result->value = readAppearance();
        return result;
    }();
    return *monitor->value;
}
