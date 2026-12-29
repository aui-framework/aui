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
// Created by alex2 on 03.01.2021.
//

#pragma once

#include <AUI/Util/AMetric.h>
#include "AUI/Common/IStringable.h"
#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>

namespace ass {
    /**
     * @brief Controls the fixed size of AView.
     * @ingroup ass_properties
     */
    struct FixedSize {
        unset_wrap<AMetric> width;
        unset_wrap<AMetric> height;

        FixedSize(const unset_wrap<AMetric>& width, const unset_wrap<AMetric>& height) : width(width), height(height) {}
        explicit FixedSize(const AMetric& side) : width(side), height(side) {}

        [[nodiscard]] detail::ModifierFields modifierFields() const {
            using enum detail::ModifierFields::Field;
            return detail::ModifierFields::axes(FIXED_WIDTH, FIXED_HEIGHT, width, height);
        }
        API_AUI_VIEWS void apply(AView& view) const;
    };


    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<FixedSize>: IPropertyBase, IStringable {
        private:
            FixedSize mInfo;

        public:
            Property(const FixedSize& info) : mInfo(info) {
            }

            void applyFor(AView* view) override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            AString toString() const override {
                return "FixedSize(w={}, h={})"_format(mInfo.width, mInfo.height);
            }
        };
    }

    API_AUI_VIEWS Modifier operator|(Modifier thiz, FixedSize value);
}