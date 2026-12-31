/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <string_view>
#include <AUI/api.h>

struct AFontStyle;

namespace aui {

/**
 * @brief Measures text the way the active renderer draws it.
 * @details
 * Layouts, cursors and selections are computed with these numbers, so the engine has to match the renderer: ARender
 * rasterizes glyphs one by one with FreeType, the regfx renderer shapes whole lines. Drawing itself goes through
 * `ACanvas::newMultiStringCanvas`.
 *
 * The FreeType engine of ARender is current unless a renderer installs its own. UI thread only.
 */
class API_AUI_VIEWS ITextEngine {
public:
    virtual ~ITextEngine() = default;

    /**
     * @param line text without line breaks
     * @return advance width of the line, in pixels
     */
    [[nodiscard]]
    virtual float measureLine(const AFontStyle& style, std::u32string_view line) = 0;

    /**
     * @return advance width of a space, in pixels
     */
    [[nodiscard]]
    virtual float spaceWidth(const AFontStyle& style) = 0;

    [[nodiscard]]
    static ITextEngine& current();

    /**
     * @param engine the engine to use, not owned; nullptr restores the default one
     */
    static void setCurrent(ITextEngine* engine);
};

}   // namespace aui
