// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Common/AProperty.h>
#include <emscripten.h>

namespace {
AProperty<AAppearance>& preference() {
    static AProperty<AAppearance> value;
    return value;
}
}   // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void auiAppearanceChanged(int dark, int contrast) {
    preference() = AAppearance { dark ? AColorScheme::DARK : AColorScheme::LIGHT, float(contrast) };
}

EM_JS(void, observeAppearance, (), {
    if (typeof matchMedia !== 'function') return;
    const dark = matchMedia('(prefers-color-scheme: dark)');
    const more = matchMedia('(prefers-contrast: more)');
    const less = matchMedia('(prefers-contrast: less)');
    const forced = matchMedia('(forced-colors: active)');
    const update = () => _auiAppearanceChanged(dark.matches, more.matches || forced.matches ? 1 : less.matches ? -1 : 0);
    for (const media of [dark, more, less, forced]) media.addEventListener('change', update);
    update();
});

AAppearance aui::platform::systemAppearance() {
    static auto& value = []() -> auto& {
        observeAppearance();
        return preference();
    }();
    return *value;
}
