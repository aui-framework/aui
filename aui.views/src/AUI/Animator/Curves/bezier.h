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

#include <glm/vec2.hpp>

namespace aui::animation_curves {
/** A cubic timing function with endpoints (0, 0) and (1, 1). Both control point x coordinates must be in [0, 1]. */
class CubicBezier {
public:
    constexpr CubicBezier(glm::vec2 first, glm::vec2 second) : mFirst(first), mSecond(second) {}

    [[nodiscard]] float operator()(float time) const noexcept {
        if (time <= 0.f || time >= 1.f || (mFirst.x == mFirst.y && mSecond.x == mSecond.y)) {
            return time;
        }

        // Time is x on the curve. Invert x(t) before evaluating y(t).
        float low = 0.f;
        float high = 1.f;
        for (int i = 0; i < 20; ++i) {
            const float t = (low + high) * 0.5f;
            const float x = coordinate(mFirst.x, mSecond.x, t);
            if (x == time) {
                return coordinate(mFirst.y, mSecond.y, t);
            }
            if (x < time) {
                low = t;
            } else {
                high = t;
            }
        }
        return coordinate(mFirst.y, mSecond.y, (low + high) * 0.5f);
    }

private:
    glm::vec2 mFirst;
    glm::vec2 mSecond;

    static constexpr float coordinate(float a, float b, float t) noexcept {
        const float u = 1.f - t;
        return 3.f * u * t * (u * a + t * b) + t * t * t;
    }
};

class Standard : public CubicBezier {
public:
    Standard() : CubicBezier({ 0.4f, 0.f }, { 0.2f, 1.f }) {}
};
}   // namespace aui::animation_curves
