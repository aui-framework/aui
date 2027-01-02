// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Interaction.h"
#include "Text.h"
#include <AUI/ASS/Property/Visibility.h>
#include <AUI/Util/Declarative/Modifiers.h>

namespace material {
struct Button {
    enum class Style {
        FILLED,
        OUTLINED,
        TEXT,
    };

    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> text = AString {};
    Style style = Style::FILLED;
    std::function<void()> onClick;
    aui::contract::In<bool> enabled = true;
    _<AInteractionSource> interactionSource;

    static _<AViewContainer> render(Button p, aui::Children content = {}) {
        using namespace ass;
        const ControlInteraction interaction { std::move(p.enabled), std::move(p.interactionSource) };
        const auto style = p.style;
        const auto role = style == Style::FILLED ? &ColorScheme::onPrimary : &ColorScheme::primary;
        const auto padding = style == Style::TEXT ? layout::TEXT_BUTTON_PADDING : layout::BUTTON_PADDING;
        const auto radius = layout::BUTTON_HEIGHT * 0.5f;
        auto target = aui::makeView(aui::Centered {
            .modifier = interaction.action(std::move(p.modifier), std::move(p.onClick)),
        });
        const auto colors = MaterialTheme::colors(*target);
        // A disabled ancestor also disables the button. The face may outlive the target.
        const aui::contract::In<bool> enabled = aui::react::makeExpression([weak = _weak<AView>(target)] {
            auto view = weak.lock();
            return view && *view->enabled();
        });
        const auto ink = _new<APropertyPrecomputed<AColor>>(AUI_REACT(
            *enabled ? (*colors).*role : detail::withAlpha(colors->onSurface, detail::DISABLED_CONTENT_OPACITY)));
        const auto feedback = interaction.indication(AUI_REACT(**ink), radius, Ripple::Origin::PARENT_CONTACT);
        const auto size = aui::Modifier {} | aui::FillMaxWidth {} | Visibility::UNREACHABLE;
        auto face = aui::makeView(aui::Centered {
            .modifier = AUI_REACT(
                size | background(style, radius, *colors, *enabled) | feedback | aui::Padding { 0_dp, padding }),
        });
        localContentColor.provide(*face, ink);
        localTextStyle.provide(*face, &Typography::labelLarge);
        if (content.empty()) {
            content << Text { .text = std::move(p.text) };
        }
        face->addView(aui::makeView(aui::Row {
            .modifier = MinSize { {}, layout::BUTTON_HEIGHT },
            .horizontalArrangement = aui::Arrangement::spacedBy(layout::BUTTON_CONTENT_GAP),
            .verticalAlignment = aui::Alignment::CenterVertically,
        }, std::move(content)));
        target->addView(std::move(face));
        return target;
    }

private:
    static aui::Modifier background(Style style, AMetric radius, const ColorScheme& colors, bool enabled) {
        const auto shape = aui::RoundedCornerShape { radius };
        const auto disabled = detail::withAlpha(colors.onSurface, detail::DISABLED_CONTAINER_OPACITY);
        if (style == Style::FILLED) {
            return aui::Modifier {} | aui::Background { enabled ? colors.primary : disabled, shape };
        }
        if (style == Style::OUTLINED) {
            return aui::Modifier {} | aui::Stroke { layout::OUTLINE, enabled ? colors.outline : disabled, shape };
        }
        return {};
    }
};

struct OutlinedButton {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> text = AString {};
    std::function<void()> onClick;
    aui::contract::In<bool> enabled = true;
    _<AInteractionSource> interactionSource;

    static _<AViewContainer> render(OutlinedButton p, aui::Children content = {}) {
        return Button::render({
            .modifier = std::move(p.modifier),
            .text = std::move(p.text),
            .style = Button::Style::OUTLINED,
            .onClick = std::move(p.onClick),
            .enabled = std::move(p.enabled),
            .interactionSource = std::move(p.interactionSource),
        }, std::move(content));
    }
};

struct TextButton {
    aui::contract::In<aui::Modifier> modifier;
    aui::contract::In<AString> text = AString {};
    std::function<void()> onClick;
    aui::contract::In<bool> enabled = true;
    _<AInteractionSource> interactionSource;

    static _<AViewContainer> render(TextButton p, aui::Children content = {}) {
        return Button::render({
            .modifier = std::move(p.modifier),
            .text = std::move(p.text),
            .style = Button::Style::TEXT,
            .onClick = std::move(p.onClick),
            .enabled = std::move(p.enabled),
            .interactionSource = std::move(p.interactionSource),
        }, std::move(content));
    }
};
}   // namespace material
