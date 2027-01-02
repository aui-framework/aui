// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Common/AProperty.h>
#import <UIKit/UIKit.h>

namespace {
AAppearance readAppearance(UITraitCollection* traits) {
    return {
        traits.userInterfaceStyle == UIUserInterfaceStyleDark ? AColorScheme::DARK : AColorScheme::LIGHT,
        traits.accessibilityContrast == UIAccessibilityContrastHigh ? 1.f : 0.f,
    };
}

AProperty<AAppearance>& preference() {
    static AProperty<AAppearance> value { readAppearance(UIScreen.mainScreen.traitCollection) };
    return value;
}
}   // namespace

AAppearance aui::platform::systemAppearance() {
    return *preference();
}

// The scene still reports system traits when the window overrides its style.
extern "C" void auiSceneAppearanceChanged(UIWindowScene* scene) {
    preference() = readAppearance(scene.traitCollection);
}
