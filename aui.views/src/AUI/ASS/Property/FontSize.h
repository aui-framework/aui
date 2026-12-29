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
// Created by alex2 on 01.01.2021.
//

#pragma once

#include <AUI/Util/AMetric.h>
#include "IProperty.h"
#include <AUI/Util/Declarative/Modifier.h>
#include "AUI/Common/IStringable.h"

namespace ass {

    /**
     * @brief Controls the font size of AView.
     * @ingroup ass_properties
     */
    struct FontSize {
        AMetric size;

        [[nodiscard]] detail::ModifierFields modifierFields() const {
            return detail::ModifierFields::FONT_SIZE;
        }
        API_AUI_VIEWS void apply(AView& view) const;
    };

    API_AUI_VIEWS Modifier operator|(Modifier thiz, FontSize value);

    /** Additional advance per character, applied to both measurement and drawing. */
    struct LetterSpacing {
        AMetric spacing;

        [[nodiscard]] detail::ModifierFields modifierFields() const {
            return detail::ModifierFields::LETTER_SPACING;
        }
        API_AUI_VIEWS void apply(AView& view) const;
    };

    API_AUI_VIEWS Modifier operator|(Modifier thiz, LetterSpacing value);

    namespace legacy {
        template<>
        struct API_AUI_VIEWS Property<FontSize>: IPropertyBase, IStringable {
        private:
            FontSize mInfo;

        public:
            Property(FontSize info) : mInfo(info) {

            }

            void applyFor(AView* view) override;

            [[nodiscard]]
            const auto& value() const noexcept {
                return mInfo;
            }

            AString toString() const override {
                return "FontSize({})"_format(mInfo.size);
            }
        };
    }
}
