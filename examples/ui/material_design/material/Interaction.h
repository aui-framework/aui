// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Ripple.h"
#include "Theme.h"
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Cursor.h>
#include <AUI/ASS/Property/Enabled.h>
#include <AUI/ASS/Property/MinSize.h>
#include <AUI/Util/Declarative/AInteractionSource.h>

namespace material {
namespace detail {
inline constexpr float DISABLED_CONTAINER_OPACITY = 0.12f;
inline constexpr float DISABLED_CONTENT_OPACITY = 0.38f;

inline AColor withAlpha(AColor color, float alpha) {
    color.a = alpha;
    return color;
}
}   // namespace detail

// The parent handles the full touch target. Its child owns the visible mask and feedback.
class ControlInteraction {
public:
    ControlInteraction(aui::contract::In<bool> enabled, _<AInteractionSource> source)
        : mEnabled(std::move(enabled)), mSource(source ? std::move(source) : _new<AInteractionSource>()) {}

    aui::contract::In<aui::Modifier> action(
        aui::contract::In<aui::Modifier> modifier, std::function<void()> onClick) const {
        const auto enabled = mEnabled;
        if (onClick) {
            onClick = [enabled, click = std::move(onClick)] {
                if (*enabled) {
                    click();
                }
            };
        }
        const auto target = aui::Modifier {} | ass::MinSize { {}, layout::TOUCH_TARGET }
                            | ass::Clickable { .interactionSource = mSource, .onClick = std::move(onClick) };
        const auto active = aui::Modifier {} | ACursor::POINTER;
        const auto disabled = aui::Modifier {} | ass::Enabled { false };
        return AUI_REACT(*modifier | target | (*enabled ? active : disabled));
    }

    aui::Modifier indication(aui::contract::In<AColor> ink, AMetric radius, Ripple::Origin origin) const {
        using namespace std::chrono_literals;
        const auto source = mSource;
        const auto enabled = mEnabled;
        const auto alpha = aui::animateAsState(AUI_REACT(layerOpacity(*source)), [source] {
            return aui::Tween {
                .duration = source->focused() ? 45ms : 15ms,
                .easing = aui::animation_curves::Linear {},
            };
        });
        return aui::Modifier {}
               | AUI_REACT(ass::SolidFill {
                     stateLayer(*ink, *enabled ? *alpha : 0.f), ass::AShapeRoundedRectangle { radius },
                 })
               | Ripple {
                     .color = AUI_REACT(stateLayer(*ink, *enabled ? opacity::PRESS : 0.f)),
                     .radius = radius,
                     .interactionSource = mSource,
                     .origin = origin,
                 };
    }

private:
    aui::contract::In<bool> mEnabled;
    _<AInteractionSource> mSource;

    static float layerOpacity(const AInteractionSource& source) {
        if (source.focused()) {
            return opacity::FOCUS;
        }
        return source.hovered() ? opacity::HOVER : 0.f;
    }

    static AColor stateLayer(AColor ink, float alpha) {
        ink.a *= alpha;
        return ink;
    }
};
}   // namespace material
