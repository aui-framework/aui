// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Common/AColor.h>
#include <AUI/Platform/AApplication.h>

namespace material {
// Material 3 baseline roles and tones from AndroidX ColorLightTokens, ColorDarkTokens and PaletteTokens.
struct ColorScheme {
    AColor primary;
    AColor onPrimary;
    AColor primaryContainer;
    AColor onPrimaryContainer;
    AColor inversePrimary;

    AColor secondary;
    AColor onSecondary;
    AColor secondaryContainer;
    AColor onSecondaryContainer;

    AColor tertiary;
    AColor onTertiary;
    AColor tertiaryContainer;
    AColor onTertiaryContainer;

    AColor background;
    AColor onBackground;
    AColor surface;
    AColor onSurface;
    AColor surfaceVariant;
    AColor onSurfaceVariant;
    AColor surfaceTint;
    AColor inverseSurface;
    AColor inverseOnSurface;

    AColor surfaceBright;
    AColor surfaceDim;
    AColor surfaceContainer;
    AColor surfaceContainerHigh;
    AColor surfaceContainerHighest;
    AColor surfaceContainerLow;
    AColor surfaceContainerLowest;

    AColor error;
    AColor onError;
    AColor errorContainer;
    AColor onErrorContainer;

    AColor outline;
    AColor outlineVariant;
    AColor scrim;

    // Fixed roles have the same default tones on light and dark surfaces.
    AColor primaryFixed = 0xeaddff_rgb;
    AColor primaryFixedDim = 0xd0bcff_rgb;
    AColor onPrimaryFixed = 0x21005d_rgb;
    AColor onPrimaryFixedVariant = 0x4f378b_rgb;

    AColor secondaryFixed = 0xe8def8_rgb;
    AColor secondaryFixedDim = 0xccc2dc_rgb;
    AColor onSecondaryFixed = 0x1d192b_rgb;
    AColor onSecondaryFixedVariant = 0x4a4458_rgb;

    AColor tertiaryFixed = 0xffd8e4_rgb;
    AColor tertiaryFixedDim = 0xefb8c8_rgb;
    AColor onTertiaryFixed = 0x31111d_rgb;
    AColor onTertiaryFixedVariant = 0x633b48_rgb;
};

inline constexpr ColorScheme LIGHT {
    .primary = 0x6750a4_rgb,
    .onPrimary = 0xffffff_rgb,
    .primaryContainer = 0xeaddff_rgb,
    .onPrimaryContainer = 0x21005d_rgb,
    .inversePrimary = 0xd0bcff_rgb,

    .secondary = 0x625b71_rgb,
    .onSecondary = 0xffffff_rgb,
    .secondaryContainer = 0xe8def8_rgb,
    .onSecondaryContainer = 0x1d192b_rgb,

    .tertiary = 0x7d5260_rgb,
    .onTertiary = 0xffffff_rgb,
    .tertiaryContainer = 0xffd8e4_rgb,
    .onTertiaryContainer = 0x31111d_rgb,

    .background = 0xfef7ff_rgb,
    .onBackground = 0x1d1b20_rgb,
    .surface = 0xfef7ff_rgb,
    .onSurface = 0x1d1b20_rgb,
    .surfaceVariant = 0xe7e0ec_rgb,
    .onSurfaceVariant = 0x49454f_rgb,
    .surfaceTint = 0x6750a4_rgb,
    .inverseSurface = 0x322f35_rgb,
    .inverseOnSurface = 0xf5eff7_rgb,

    .surfaceBright = 0xfef7ff_rgb,
    .surfaceDim = 0xded8e1_rgb,
    .surfaceContainer = 0xf3edf7_rgb,
    .surfaceContainerHigh = 0xece6f0_rgb,
    .surfaceContainerHighest = 0xe6e0e9_rgb,
    .surfaceContainerLow = 0xf7f2fa_rgb,
    .surfaceContainerLowest = 0xffffff_rgb,

    .error = 0xb3261e_rgb,
    .onError = 0xffffff_rgb,
    .errorContainer = 0xf9dedc_rgb,
    .onErrorContainer = 0x410e0b_rgb,

    .outline = 0x79747e_rgb,
    .outlineVariant = 0xcac4d0_rgb,
    .scrim = 0x000000_rgb,
};

inline constexpr ColorScheme DARK {
    .primary = 0xd0bcff_rgb,
    .onPrimary = 0x381e72_rgb,
    .primaryContainer = 0x4f378b_rgb,
    .onPrimaryContainer = 0xeaddff_rgb,
    .inversePrimary = 0x6750a4_rgb,

    .secondary = 0xccc2dc_rgb,
    .onSecondary = 0x332d41_rgb,
    .secondaryContainer = 0x4a4458_rgb,
    .onSecondaryContainer = 0xe8def8_rgb,

    .tertiary = 0xefb8c8_rgb,
    .onTertiary = 0x492532_rgb,
    .tertiaryContainer = 0x633b48_rgb,
    .onTertiaryContainer = 0xffd8e4_rgb,

    .background = 0x141218_rgb,
    .onBackground = 0xe6e0e9_rgb,
    .surface = 0x141218_rgb,
    .onSurface = 0xe6e0e9_rgb,
    .surfaceVariant = 0x49454f_rgb,
    .onSurfaceVariant = 0xcac4d0_rgb,
    .surfaceTint = 0xd0bcff_rgb,
    .inverseSurface = 0xe6e0e9_rgb,
    .inverseOnSurface = 0x322f35_rgb,

    .surfaceBright = 0x3b383e_rgb,
    .surfaceDim = 0x141218_rgb,
    .surfaceContainer = 0x211f26_rgb,
    .surfaceContainerHigh = 0x2b2930_rgb,
    .surfaceContainerHighest = 0x36343b_rgb,
    .surfaceContainerLow = 0x1d1b20_rgb,
    .surfaceContainerLowest = 0x0f0d13_rgb,

    .error = 0xf2b8b5_rgb,
    .onError = 0x601410_rgb,
    .errorContainer = 0x8c1d18_rgb,
    .onErrorContainer = 0xf9dedc_rgb,

    .outline = 0x938f99_rgb,
    .outlineVariant = 0x49454f_rgb,
    .scrim = 0x000000_rgb,
};

// The workshop increases contrast by moving foreground roles toward black or white.
inline ColorScheme colorScheme(AAppearance appearance) {
    const bool dark = appearance.colorScheme == AColorScheme::DARK;
    auto colors = dark ? DARK : LIGHT;
    if (appearance.contrast <= 0.f) {
        return colors;
    }
    const auto contrast = glm::min(appearance.contrast, 1.f);
    auto strengthen = [contrast](AColor target, auto&... roles) {
        ((roles = glm::mix(glm::vec4(roles), glm::vec4(target), contrast)), ...);
    };
    const auto ink = dark ? AColor::WHITE : AColor::BLACK;
    const auto paper = dark ? AColor::BLACK : AColor::WHITE;
    strengthen(ink, colors.primary, colors.secondary, colors.tertiary, colors.error,
               colors.onSurface, colors.onSurfaceVariant, colors.onBackground, colors.outline,
               colors.outlineVariant, colors.onPrimaryContainer, colors.onSecondaryContainer,
               colors.onTertiaryContainer, colors.onErrorContainer, colors.inverseSurface);
    strengthen(paper, colors.onPrimary, colors.onSecondary, colors.onTertiary, colors.onError,
               colors.inverseOnSurface, colors.inversePrimary);
    colors.surfaceTint = colors.primary;
    return colors;
}
}   // namespace material
