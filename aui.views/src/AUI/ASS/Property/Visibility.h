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

#include "IProperty.h"
#include <AUI/Enum/Visibility.h> // defined here
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass::legacy {
    template<>
    struct API_AUI_VIEWS Property<Visibility>: IPropertyBase, IStringable {
    private:
        Visibility mInfo;

    public:
        Property(const Visibility& visibility) : mInfo(visibility) {

        }

        void applyFor(AView* view) override;

        [[nodiscard]]
        const auto& value() const noexcept {
            return mInfo;
        }

        AString toString() const override {
            return "Visibility({})"_format(mInfo);
        }
    };

    }   // namespace ass::legacy

    namespace ass {
    API_AUI_VIEWS Modifier operator|(Modifier thiz, Visibility value);
    }
