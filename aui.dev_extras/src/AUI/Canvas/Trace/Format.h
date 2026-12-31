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

// frame.json: what the recorder writes and the player reads. A command is [name, arguments...].

#include <AUI/Json/AJson.h>
#include <AUI/Render/ABorderStyle.h>
#include <AUI/Render/APaint.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace aui::canvastrace::format {

inline constexpr int VERSION = 1;

inline AJson::Array floats(std::initializer_list<float> values) {
    AJson::Array result;
    for (float v : values) {
        result << AJson(double(v));
    }
    return result;
}

inline AJson vec(glm::vec2 v) { return AJson(floats({ v.x, v.y })); }
inline AJson color(const AColor& c) { return AJson(floats({ c.r, c.g, c.b, c.a })); }

inline AJson matrix(const glm::mat4& m) {
    AJson::Array result;
    for (int i = 0; i < 16; ++i) {
        result << AJson(double(glm::value_ptr(m)[i]));
    }
    return AJson(std::move(result));
}

inline float number(const AJson& v) { return float(v.asNumber()); }
inline glm::vec2 toVec(const AJson& v) { return { number(v.asArray()[0]), number(v.asArray()[1]) }; }

inline glm::vec4 toVec4(const AJson& v) {
    const auto& a = v.asArray();
    return { number(a[0]), number(a[1]), number(a[2]), number(a[3]) };
}

inline AColor toColor(const AJson& v) {
    const auto c = toVec4(v);
    return AColor(c.r, c.g, c.b, c.a);
}

inline glm::mat4 toMatrix(const AJson& v) {
    glm::mat4 result;
    for (int i = 0; i < 16; ++i) {
        glm::value_ptr(result)[i] = number(v.asArray()[i]);
    }
    return result;
}

}   // namespace aui::canvastrace::format
