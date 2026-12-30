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


#include <AUI/Platform/ACursor.h>
#include <AUI/Util/AMetric.h>
#include "AUI/Common/IStringable.h"
#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>

namespace ass {

    /**
     * @brief Controls the gap between elements of the container. Basically acts like a margin, but the gaps appear
     * between views only, not around them.
     *
     * @ingroup ass_properties
     */
    struct LayoutSpacing {
        AMetric spacing;
    };

    API_AUI_VIEWS Modifier operator|(Modifier thiz, LayoutSpacing value);

    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<LayoutSpacing>: IPropertyBase, IStringable {
        private:
            LayoutSpacing mInfo;

        public:
            Property(const LayoutSpacing& info) : mInfo(info) {

            }

            void applyFor(AView* view) override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            AString toString() const override { return "LayoutSpacing({})"_format(mInfo.spacing); }
        };
    }
}