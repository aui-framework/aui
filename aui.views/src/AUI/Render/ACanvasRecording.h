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

#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <AUI/Font/AFontStyle.h>

namespace aui {

class IPrerenderedString;

/**
 * @brief What a prerendered string was made of.
 */
struct TextSource {
    struct Run {
        glm::ivec2 position;
        std::u32string text;
    };

    AFontStyle style;
    std::vector<Run> runs;
};

/**
 * @brief Implemented by an `ACanvas` that records calls to play them with any renderer.
 * @details
 * Such canvas can't take what a renderer has prepared for itself (glyphs of a prerendered string, cached offscreen
 * textures of views): views give it what they are made of instead. See `aui::canvastrace::captureFrame`.
 */
class ICanvasRecorder {
public:
    virtual ~ICanvasRecorder() = default;

    /**
     * @brief A prerendered string is drawn.
     */
    virtual void prerenderedText(const TextSource& source) = 0;
};

/**
 * @brief Whether renderers keep what canvas recording needs: the text of prerendered strings and the pixels of
 * uploaded textures.
 * @details
 * Off by default, as it costs memory. Turn it on before the first window is created.
 */
API_AUI_VIEWS void setCanvasRecordingEnabled(bool enabled) noexcept;

[[nodiscard]]
API_AUI_VIEWS bool isCanvasRecordingEnabled() noexcept;

}   // namespace aui
