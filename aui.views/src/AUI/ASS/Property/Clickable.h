// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/InteractionSource.h>
#include <AUI/Util/Declarative/Modifier.h>

namespace ass {
/** Make a surface clickable. Both fields are optional. An existing view's click handlers continue to run. */
struct Clickable {
    _<aui::InteractionSource> interactionSource;
    std::function<void()> onClick;
};

API_AUI_VIEWS Modifier operator|(Modifier modifier, Clickable clickable);
}   // namespace ass
