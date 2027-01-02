// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "ColorScheme.h"
#include <AUI/ASS/Property/SolidFill.h>
#include <AUI/ASS/Property/FixedSize.h>
#include <AUI/ASS/Property/Font.h>
#include <AUI/ASS/Property/FontSize.h>
#include <AUI/ASS/Property/FontRendering.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/ASS/Property/Padding.h>
#include <AUI/ASS/Property/TextColor.h>
#include <AUI/ASS/Property/VerticalAlign.h>
#include <AUI/Util/Declarative/Containers.h>
#include <AUI/Util/Declarative/CompositionLocal.h>
#include <AUI/View/ALabel.h>

namespace material {
namespace typography {
inline constexpr AStringView REGULAR = ":material/fonts/Roboto-Regular.ttf";
inline constexpr AStringView MEDIUM = ":material/fonts/Roboto-Medium.ttf";

struct TextStyle {
    AMetric size;
    AMetric lineHeight;
    AMetric letterSpacing;
    AStringView font = REGULAR;

    bool operator==(const TextStyle&) const = default;
};

// Material 3 1.8.2 TypeScaleTokens in sp at the default font scale.
constexpr AMetric sp(float value) {
    return { value * 0.75f, AMetric::T_PT };
}

inline constexpr TextStyle DISPLAY_LARGE { sp(57), sp(64), sp(-0.2f) };
inline constexpr TextStyle DISPLAY_MEDIUM { sp(45), sp(52), sp(0) };
inline constexpr TextStyle DISPLAY_SMALL { sp(36), sp(44), sp(0) };
inline constexpr TextStyle HEADLINE_LARGE { sp(32), sp(40), sp(0) };
inline constexpr TextStyle HEADLINE_MEDIUM { sp(28), sp(36), sp(0) };
inline constexpr TextStyle HEADLINE_SMALL { sp(24), sp(32), sp(0) };
inline constexpr TextStyle TITLE_LARGE { sp(22), sp(28), sp(0) };
inline constexpr TextStyle TITLE_MEDIUM { sp(16), sp(24), sp(0.2f), MEDIUM };
inline constexpr TextStyle TITLE_SMALL { sp(14), sp(20), sp(0.1f), MEDIUM };
inline constexpr TextStyle BODY_LARGE { sp(16), sp(24), sp(0.5f) };
inline constexpr TextStyle BODY_MEDIUM { sp(14), sp(20), sp(0.2f) };
inline constexpr TextStyle BODY_SMALL { sp(12), sp(16), sp(0.4f) };
inline constexpr TextStyle LABEL_LARGE { sp(14), sp(20), sp(0.1f), MEDIUM };
inline constexpr TextStyle LABEL_MEDIUM { sp(12), sp(16), sp(0.5f), MEDIUM };
inline constexpr TextStyle LABEL_SMALL { sp(11), sp(16), sp(0.5f), MEDIUM };
}   // namespace typography

struct Typography {
    typography::TextStyle displayLarge = typography::DISPLAY_LARGE;
    typography::TextStyle displayMedium = typography::DISPLAY_MEDIUM;
    typography::TextStyle displaySmall = typography::DISPLAY_SMALL;
    typography::TextStyle headlineLarge = typography::HEADLINE_LARGE;
    typography::TextStyle headlineMedium = typography::HEADLINE_MEDIUM;
    typography::TextStyle headlineSmall = typography::HEADLINE_SMALL;
    typography::TextStyle titleLarge = typography::TITLE_LARGE;
    typography::TextStyle titleMedium = typography::TITLE_MEDIUM;
    typography::TextStyle titleSmall = typography::TITLE_SMALL;
    typography::TextStyle bodyLarge = typography::BODY_LARGE;
    typography::TextStyle bodyMedium = typography::BODY_MEDIUM;
    typography::TextStyle bodySmall = typography::BODY_SMALL;
    typography::TextStyle labelLarge = typography::LABEL_LARGE;
    typography::TextStyle labelMedium = typography::LABEL_MEDIUM;
    typography::TextStyle labelSmall = typography::LABEL_SMALL;

    bool operator==(const Typography&) const = default;
};

namespace layout {
inline constexpr AMetric OUTLINE = 1_dp;
inline constexpr AMetric ACTIVE_OUTLINE = 2_dp;
inline constexpr AMetric TEXT_BUTTON_PADDING = 12_dp;
inline constexpr AMetric CHECKBOX_RADIUS = 2_dp;
inline constexpr AMetric TOUCH_TARGET = 48_dp;
inline constexpr AMetric BUTTON_HEIGHT = 40_dp;
inline constexpr AMetric BUTTON_PADDING = 24_dp;
inline constexpr AMetric BUTTON_CONTENT_GAP = 8_dp;
inline constexpr AMetric FIELD_HEIGHT = 56_dp;
inline constexpr AMetric FIELD_HORIZONTAL_INSET = 16_dp;
inline constexpr AMetric FIELD_VERTICAL_INSET = 8_dp;
inline constexpr AMetric FIELD_RADIUS = 4_dp;
inline constexpr AMetric MARK_SIZE = 20_dp;
inline constexpr AMetric STATE_LAYER = 40_dp;
}   // namespace layout

namespace opacity {
inline constexpr float HOVER = 0.08f;
inline constexpr float FOCUS = 0.12f;
inline constexpr float PRESS = 0.16f;
}   // namespace opacity

using aui::operator+=;

using ColorRole = AColor ColorScheme::*;
using Color = std::variant<ColorRole, AColor>;
using ContentColor = std::variant<ColorRole, AColor, _<APropertyPrecomputed<AColor>>>;
using TypographyRole = typography::TextStyle Typography::*;
using ContentTextStyle =
    std::variant<TypographyRole, typography::TextStyle, _<APropertyPrecomputed<typography::TextStyle>>>;

inline const aui::CompositionLocal<ContentColor> localContentColor { &ColorScheme::onSurface };
inline const aui::CompositionLocal<ContentTextStyle> localTextStyle { &Typography::bodyLarge };

struct MaterialTheme {
    using Palette = aui::contract::In<ColorScheme>;
    using Type = aui::contract::In<Typography>;

    aui::contract::In<aui::Modifier> modifier;
    AOptional<Palette> colorScheme;
    AOptional<Type> typography;

    static _<AViewContainer> render(MaterialTheme p, aui::Children content = {}) {
        auto view = aui::makeView(aui::Stacked { .modifier = std::move(p.modifier) });
        if (p.colorScheme) {
            provide(*view, std::move(*p.colorScheme));
        }
        if (p.typography) {
            localTypography().provide(*view, _new<Type>(std::move(*p.typography)));
        }
        view->setViews(std::move(content));
        return view;
    }

    static void provide(AView& root, Palette palette) {
        localPalette().provide(root, _new<Palette>(std::move(palette)));
    }

    template <std::invocable Content>
    static decltype(auto) provide(Palette palette, Content&& content) {
        return localPalette().provide(_new<Palette>(std::move(palette)), std::forward<Content>(content));
    }

    /** A retained binding to the nearest palette and content color. */
    class Colors {
        friend class MaterialTheme;

    public:
        const ColorScheme* operator->() const & { return &**this; }
        const ColorScheme* operator->() const && = delete; // ====================> Save colors() before AUI_REACT.
        const ColorScheme& operator*() const & {
            return scheme(**mPalette);
        }
        const ColorScheme& operator*() const && = delete;

        AColor content() const {
            return resolveContent(**mContent, **mPalette);
        }

        AColor resolve(const Color& color) const {
            return std::visit(aui::lambda_overloaded {
                [this](ColorRole role) { return role ? (**this).*role : content(); },
                [](AColor color) { return color; },
            }, color);
        }

    private:
        Colors(_<AProperty<_<Palette>>> palette, _<AProperty<ContentColor>> content)
            : mPalette(std::move(palette)), mContent(std::move(content)) {}

        _<AProperty<_<Palette>>> mPalette;
        _<AProperty<ContentColor>> mContent;
    };

    /** Read a palette role or the inherited content color in a reusable drawing modifier. */
    static AColor color(const aui::Modifier::RenderCtx& ctx, ColorRole role = nullptr) {
        auto read = [&ctx](const auto& local) {
            return ctx.view ? local.current(*ctx.view) : local.current();
        };
        const auto palette = read(localPalette());
        return role ? scheme(palette).*role : resolveContent(read(localContentColor), palette);
    }

    static Colors colors(AView& view) {
        return { localPalette().bind(view), localContentColor.bind(view) };
    }

    static Type bindTypography(AView& view) {
        const auto inherited = localTypography().bind(view);
        return aui::react::makeExpression([inherited] {
            const auto& type = **inherited;
            return type ? **type : Typography {};
        });
    }

    /** Read the construction scope when a view is unavailable. */
    static Colors colors() {
        return {
            _new<AProperty<_<Palette>>>(localPalette().current()),
            _new<AProperty<ContentColor>>(localContentColor.current()),
        };
    }

private:
    static const ColorScheme& scheme(const _<Palette>& palette) {
        return **(palette ? palette : defaultPalette());
    }

    static AColor resolveContent(const ContentColor& ink, const _<Palette>& palette) {
        return std::visit(aui::lambda_overloaded {
            [&palette](ColorRole role) { return scheme(palette).*(role ? role : &ColorScheme::onSurface); },
            [](AColor color) { return color; },
            [](const _<APropertyPrecomputed<AColor>>& color) { return **color; },
        }, ink);
    }

    static const _<Palette>& defaultPalette() {
        static const auto palette = _new<Palette>(AUI_REACT(material::colorScheme(*AApplication::inst().appearance)));
        return palette;
    }

    static const aui::CompositionLocal<_<Palette>>& localPalette() {
        static const aui::CompositionLocal<_<Palette>> palette;
        return palette;
    }

    static const aui::CompositionLocal<_<Type>>& localTypography() {
        static const aui::CompositionLocal<_<Type>> typography;
        return typography;
    }
};

inline aui::Modifier textAppearance(typography::TextStyle style, AColor ink) {
    using namespace ass;
    return aui::Modifier {} | Font { AString(style.font) } | FontSize { style.size }
           | LetterSpacing { style.letterSpacing } | FontRendering::FRACTIONAL
           | TextColor { ink } | VerticalAlign::FONT_CENTER;
}

inline aui::Modifier textStyle(typography::TextStyle style, AColor ink) {
    return textAppearance(style, ink) | ass::MinSize { {}, style.lineHeight };
}
}   // namespace material
