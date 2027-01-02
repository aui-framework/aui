// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Common/AProperty.h>
#include "ADBus.h"

namespace {
constexpr auto PORTAL = "org.freedesktop.portal.Desktop";
constexpr auto PATH = "/org/freedesktop/portal/desktop";
constexpr auto SETTINGS = "org.freedesktop.portal.Settings";
constexpr auto APPEARANCE = "org.freedesktop.appearance";

void apply(AAppearance& appearance, const std::string& key, std::uint32_t value) {
    if (key == "color-scheme") {
        appearance.colorScheme = value == 1 ? AColorScheme::DARK : AColorScheme::LIGHT;
    } else if (key == "contrast") {
        appearance.contrast = value == 1 ? 1.f : 0.f;
    }
}

// Read the two uint32 keys from the same snapshot. Ignore other variant types, including accent-color (ddd).
AAppearance readAppearance(ADBus& bus) {
    auto request = aui::ptr::manage_unique(
        dbus_message_new_method_call(PORTAL, PATH, SETTINGS, "ReadAll"), dbus_message_unref);
    if (!request) {
        return {};
    }
    DBusMessageIter args;
    dbus_message_iter_init_append(request.get(), &args);
    aui::dbus::iter_append(&args, AVector<std::string> { APPEARANCE });
    auto reply = aui::ptr::manage_unique(
        dbus_connection_send_with_reply_and_block(bus.handle(), request.get(), 500, nullptr), dbus_message_unref);
    if (!reply || !dbus_message_has_signature(reply.get(), "a{sa{sv}}")) {
        return {};
    }
    dbus_message_iter_init(reply.get(), &args);
    using Settings = AMap<std::string, AMap<std::string, aui::dbus::Unknown>>;
    auto groups = aui::dbus::iter_get<Settings>(&args);
    AAppearance result;
    for (auto& [key, entry] : groups[APPEARANCE]) {
        if (key == "color-scheme" || key == "contrast") {
            auto value = entry.as<aui::dbus::Variant>();
            if (auto number = std::get_if<std::uint32_t>(&value)) {
                apply(result, key, *number);
            }
        }
    }
    return result;
}

struct AppearanceMonitor {
    const _<AProperty<AAppearance>> value = _new<AProperty<AAppearance>>();
    ADBus::MessageFilter::Ownership subscription { nullptr, nullptr };

    AppearanceMonitor() {
        try {
            auto& bus = ADBus::session();
            subscription = bus.addSignalListener(
                PATH, SETTINGS, "SettingChanged",
                [value = value, thread = AThread::main()](
                    std::string group, std::string key, aui::dbus::Unknown entry) {
                    if (group != APPEARANCE || (key != "color-scheme" && key != "contrast")) {
                        return;
                    }
                    auto setting = entry.as<aui::dbus::Variant>();
                    if (auto number = std::get_if<std::uint32_t>(&setting)) {
                        thread->enqueue([value, key, number = *number] {
                            auto next = value->raw;
                            apply(next, key, number);
                            *value = next;
                        });
                    }
                });
            *value = readAppearance(bus);
        } catch (const AException&) {
            // A session bus is optional, e.g. for headless applications.
        }
    }
};
}   // namespace

AAppearance aui::platform::systemAppearance() {
    static AppearanceMonitor monitor;
    return **monitor.value;
}
