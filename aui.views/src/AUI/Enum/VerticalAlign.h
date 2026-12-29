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

#include <AUI/Reflect/AEnumerate.h>

/**
 * @brief Controls the text vertical alignment of AView.
 * @ingroup ass_properties
 */
enum class VerticalAlign {
    DEFAULT,
    MIDDLE,
    /** Center a single line by its font ascent and descent. Multiline blocks use MIDDLE alignment. */
    FONT_CENTER,
};

AUI_ENUM_VALUES(VerticalAlign, VerticalAlign::DEFAULT, VerticalAlign::MIDDLE, VerticalAlign::FONT_CENTER)
