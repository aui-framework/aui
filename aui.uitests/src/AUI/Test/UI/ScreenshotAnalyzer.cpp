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
// Created by Alex2772 on 7/8/2022.
//

#include "ScreenshotAnalyzer.h"
#include "AUI/Platform/AWindow.h"

ScreenshotAnalyzer ScreenshotAnalyzer::makeScreenshot() {
    return ASurface::current()->getRenderingContext()->makeScreenshot();
}

ScreenshotAnalyzer ScreenshotAnalyzer::clip(const _<AView>& view) const {
    // OpenGL screenshots can contain several framebuffer pixels per window pixel.
    const auto window = view->getWindow();
    const auto scale = window ? glm::vec2(mImage.size()) / glm::vec2(glm::max(window->getSize(), glm::ivec2(1)))
                              : glm::vec2(1.f);
    const auto position = view->getPositionInWindow();
    const auto pixel = [&](glm::ivec2 point) {
        return glm::uvec2(glm::clamp(glm::round(glm::vec2(point) * scale), glm::vec2(0), glm::vec2(mImage.size())));
    };
    const auto start = pixel(position);
    return clip(start, pixel(position + view->getSize()) - start);
}
