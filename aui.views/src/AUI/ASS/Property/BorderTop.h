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

#include <AUI/ASS/Property/IProperty.h>
#include <AUI/Util/AMetric.h>
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass {

    /**
     * @brief Represents top border.
     * @ingroup ass_properties
     */
    struct BorderTop {
        AMetric width;
        AColor color;

        BorderTop(std::nullptr_t): width(0) {}
        BorderTop(const AMetric &width, const AColor &color) : width(width), color(color) {}
    };


    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<BorderTop> : IPropertyBase, IStringable {
        private:
            BorderTop mInfo;

        public:
            Property(const BorderTop& info) : mInfo(info) {

            }

            void renderFor(AView* view, const ARenderContext& ctx) override;

            bool isNone() override;

            PropertySlot getPropertySlot() const override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            AString toString() const override {
                return "BorderTop(width={}, color={})"_format(mInfo.width, mInfo.color);
            }
        };
    }

    API_AUI_VIEWS Modifier operator|(Modifier thiz, BorderTop value);
}