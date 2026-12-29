// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "Theme.h"
#include <AUI/ASS/Property/Clickable.h>
#include <AUI/ASS/Property/Cursor.h>
#include <AUI/Util/Declarative/InteractionSource.h>

namespace material {
inline AColor stateLayer(AColor tint, const aui::InteractionSource& interactions) {
    if (interactions.pressed() || interactions.focused()) {
        return tint.transparentize(0.88f);
    }
    return tint.transparentize(interactions.hovered() ? 0.92f : 1.f);
}
}   // namespace material
