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
// Created by alex2 on 29.12.2020.
//

#pragma once

#include <AUI/Util/ALayoutDirection.h>
#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass {
    /**
     * @brief Represents gradient background.
     * @ingroup ass_properties
     */
    struct BackgroundGradient {
        static constexpr bool IS_BACKGROUND = true;
        API_AUI_VIEWS void draw(Modifier::RenderCtx ctx) const;

        AOptional<ALinearGradientBrush> gradient;

        BackgroundGradient(std::nullptr_t) noexcept {};
        BackgroundGradient(ALinearGradientBrush brush) noexcept: gradient(std::move(brush)) {}

        BackgroundGradient(AColor begin, AColor end, AAngleRadians angle) noexcept: gradient(ALinearGradientBrush{
                .colors = {
                        {0.f, begin},
                        {1.f, end},
                },
                .rotation = angle
        }) {}
        BackgroundGradient(AColor begin, AColor end, ALayoutDirection direction) noexcept: BackgroundGradient(begin, end, direction == ALayoutDirection::VERTICAL ? 180_deg : 90_deg) {}
    };

    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<BackgroundGradient>: IPropertyBase, IStringable {
        private:
            BackgroundGradient mInfo;

        public:
            Property(const BackgroundGradient& info) : mInfo(info) {

            }

            void renderFor(AView* view, const ARenderContext& ctx) override;

            PropertySlot getPropertySlot() const override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            AString toString() const override {
                return "BackgroundGradient({})"_format(mInfo.gradient.hasValue() ? "set" : "none");
            }

        };

    }

    API_AUI_VIEWS Modifier operator|(Modifier thiz, BackgroundGradient value);
}