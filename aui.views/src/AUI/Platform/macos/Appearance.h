// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Platform/AApplication.h>
#import <AppKit/AppKit.h>

inline NSAppearance* appAppearance() {
    if (@available(macOS 10.14, *)) {
        const auto dark = AApplication::inst().appearance->colorScheme == AColorScheme::DARK;
        return [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
    }
    return nil;
}
