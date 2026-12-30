/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "AButton.h"
#include <AUI/Platform/ASurface.h>

namespace {
class ButtonSurface final : public AViewContainer {
public:
    explicit ButtonSurface(bool isDefault) : mDefault(isDefault) {}

    bool consumesClick(const glm::ivec2&) override { return true; }

    void onViewGraphSubtreeChanged() override {
        AViewContainer::onViewGraphSubtreeChanged();
        if (!mDefault) {
            return;
        }
        mEnter = nullptr;
        if (auto window = getWindow()) {
            mEnter = connect(window->keyDown, this, [this](AInput::Key key) {
                if (key == AInput::RETURN && *enabled() && getVisibilityRecursive() == Visibility::VISIBLE) {
                    emit clicked();
                }
            });
        }
    }

private:
    bool mDefault;
    AAbstractSignal::AutoDestroyedConnection mEnter;
};
}   // namespace

_<AViewContainer> aui::buttonSurface(bool isDefault) { return _new<ButtonSurface>(isDefault); }

bool aui::isButtonSurface(const AView& view) noexcept { return dynamic_cast<const ButtonSurface*>(&view) != nullptr; }
