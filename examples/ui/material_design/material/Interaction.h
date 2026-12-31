// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Ripple.h"
#include "Theme.h"
#include <AUI/Animator/AnimatedState.h>
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Cursor.h>
#include <AUI/Util/Declarative/AInteractionSource.h>

namespace material {
// The parent handles the full touch target. Its child owns the visible mask and feedback.
class ControlInteraction {
public:
    aui::contract::In<aui::Modifier> action(
        aui::contract::In<aui::Modifier> modifier, std::function<void()> onClick) const {
        const auto target = aui::Modifier {} | ass::FixedSize { {}, layout::TOUCH_TARGET } | ACursor::POINTER
                            | ass::Clickable { .interactionSource = mSource, .onClick = std::move(onClick) };
        return AUI_REACT(target | *modifier);
    }

    aui::Modifier indication(AColor ink, AMetric radius, Ripple::Origin origin) const {
        using namespace std::chrono_literals;
        const auto source = mSource;
        const auto alpha = aui::animateAsState(AUI_REACT(layerOpacity(*source)), [source] {
            return aui::Tween {
                .duration = source->focused() ? 45ms : 15ms,
                .easing = aui::animation_curves::Linear {},
            };
        });
        return aui::Modifier {}
               | AUI_REACT(ass::SolidFill { stateLayer(ink, *alpha), ass::AShapeRoundedRectangle { radius } })
               | Ripple {
                     .color = stateLayer(ink, opacity::PRESS),
                     .radius = radius,
                     .interactionSource = mSource,
                     .origin = origin,
                 };
    }

private:
    _<AInteractionSource> mSource = _new<AInteractionSource>();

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
