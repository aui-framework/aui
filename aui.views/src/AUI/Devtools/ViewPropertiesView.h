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

#pragma once

#include <AUI/View/AScrollArea.h>

class ViewPropertiesView: public AViewContainer {
private:
    _weak<AView> mTargetView;
    _<AViewContainer> mScrollContents;

    void requestTargetUpdate();

public:
    explicit ViewPropertiesView(const _<AView>& targetView);
    void displayApplicableRule(const _<AViewContainer>& dst,
                               ADeque<ass::legacy::IPropertyBase*>& applicableDeclarations,
                               const ass::PropertyList* rule);
    glm::ivec2 onIntrinsicMeasure(AConstraints constraints) override;
    void setTargetView(const _<AView>& targetView);
};
