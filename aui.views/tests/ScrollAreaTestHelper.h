// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/View/AScrollArea.h>

namespace {
_<AScrollbar> scrollbar(const _<AViewContainer>& area, ALayoutDirection direction) {
    const auto frame = _cast<AViewContainer>(area->getViews().at(0));
    for (const auto& child : frame->getViews()) {
        if (auto bar = _cast<AScrollbar>(child); bar && bar->direction() == direction) {
            return bar;
        }
    }
    throw AException("Scroll area is missing a scrollbar");
}
}   // namespace
