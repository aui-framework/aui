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
// Created by alex2 on 07.01.2021.
//


#pragma once


#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass {

    /**
     * @brief Controls the rendering scale transform of AView.
     * @ingroup ass_properties
     */
    struct TransformScale {
        static constexpr bool IS_BACKGROUND = false;
        API_AUI_VIEWS void draw(Modifier::RenderCtx ctx) const;

        glm::vec2 scale;

        TransformScale(float scaleX, float scaleY) : scale(scaleX, scaleY) {}
        explicit TransformScale(float scale) : scale(scale) {}
    };


    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<TransformScale>: IPropertyBase, IStringable {
        private:
            TransformScale mInfo;

        public:
            Property(const TransformScale& info) : mInfo(info) {}
            void renderFor(AView* view, const ARenderContext& ctx) override;

            PropertySlot getPropertySlot() const override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            void updateInvalidPixelRect(ARect<int>& invalidRect) const override;

            AString toString() const override {
                return "TransformScale(x={}, y={})"_format(mInfo.scale.x, mInfo.scale.y);
            }
        };
    }

    API_AUI_VIEWS Modifier operator|(Modifier thiz, TransformScale value);
}