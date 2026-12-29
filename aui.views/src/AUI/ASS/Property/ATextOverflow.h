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

//
// Created by dervisdev on 1/20/2023.
//

#pragma once

#include <AUI/Platform/ACursor.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Enum/AOverflow.h> // defined here
#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass {
    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<ATextOverflow>: IPropertyBase, IStringable {
        private:
            ATextOverflow mInfo;

        public:
            Property(const ATextOverflow& info) : mInfo(info) {

            }

            void applyFor(AView* view) override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            AString toString() const override {
                return "ATextOverflow({})"_format(mInfo);
            }
        };
    }

    API_AUI_VIEWS Modifier operator|(Modifier thiz, ATextOverflow value);
}
