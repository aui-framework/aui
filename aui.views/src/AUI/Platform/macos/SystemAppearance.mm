// SPDX-License-Identifier: MPL-2.0
#include <AUI/Platform/SystemAppearance.h>
#include <AUI/Common/AProperty.h>
#include "MacosApp.h"
#import <AppKit/AppKit.h>

namespace {
AProperty<AAppearance>& preference() {
    static AProperty<AAppearance> value;
    return value;
}

// Only individual windows override appearance. NSApp continues to track the system.
void refresh() {
    AAppearance result;
    if (@available(macOS 10.14, *)) {
        auto match = [NSApp.effectiveAppearance bestMatchFromAppearancesWithNames:
            @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]];
        if ([match isEqualToString:NSAppearanceNameDarkAqua]) {
            result.colorScheme = AColorScheme::DARK;
        }
    }
    result.contrast = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast ? 1.f : 0.f;
    preference() = result;
}
}   // namespace

@interface AUIAppearanceObserver : NSObject
@end

@implementation AUIAppearanceObserver
- (void)observeValueForKeyPath:(NSString*)path ofObject:(id)object change:(NSDictionary*)change context:(void*)context {
    refresh();
}
- (void)contrastChanged:(NSNotification*)notification {
    refresh();
}
@end

AAppearance aui::platform::systemAppearance() {
    static AUIAppearanceObserver* observer = [] {
        MacosApp::inst();
        auto listener = [AUIAppearanceObserver new];
        if (@available(macOS 10.14, *)) {
            [NSApp addObserver:listener forKeyPath:@"effectiveAppearance" options:0 context:nullptr];
        }
        [NSWorkspace.sharedWorkspace.notificationCenter addObserver:listener selector:@selector(contrastChanged:)
            name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification object:nil];
        refresh();
        return listener;
    }();
    return *preference();
}
