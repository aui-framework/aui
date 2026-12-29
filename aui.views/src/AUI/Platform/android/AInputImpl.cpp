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

#include <AUI/Platform/AInput.h>

#include <android/keycodes.h>

namespace {
constexpr struct {
    int code;
    AInput::Key key;
} KEYS[] = {
    { AKEYCODE_DEL, AInput::BACKSPACE },
    { AKEYCODE_FORWARD_DEL, AInput::DEL },
    { AKEYCODE_ENTER, AInput::RETURN },
    { AKEYCODE_NUMPAD_ENTER, AInput::NUMPAD_RETURN },
    { AKEYCODE_TAB, AInput::TAB },
    { AKEYCODE_DPAD_LEFT, AInput::LEFT },
    { AKEYCODE_DPAD_RIGHT, AInput::RIGHT },
    { AKEYCODE_DPAD_UP, AInput::UP },
    { AKEYCODE_DPAD_DOWN, AInput::DOWN },
    { AKEYCODE_MOVE_HOME, AInput::HOME },
    { AKEYCODE_MOVE_END, AInput::END },
    { AKEYCODE_SPACE, AInput::SPACE },
};
}   // namespace

AInput::Key AInput::fromNative(int code) {
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z) {
        return static_cast<Key>(A + (code - AKEYCODE_A));
    }
    if (code >= AKEYCODE_0 && code <= AKEYCODE_9) {
        return static_cast<Key>(NUM0 + (code - AKEYCODE_0));
    }
    for (auto entry : KEYS) {
        if (entry.code == code) {
            return entry.key;
        }
    }
    return UNKNOWN;
}

int AInput::toNative(Key key) {
    if (key >= A && key <= Z) {
        return AKEYCODE_A + (key - A);
    }
    if (key >= NUM0 && key <= NUM9) {
        return AKEYCODE_0 + (key - NUM0);
    }
    for (auto entry : KEYS) {
        if (entry.key == key) {
            return entry.code;
        }
    }
    return AKEYCODE_UNKNOWN;
}

bool AInput::native::isKeyDown(Key k) {
    return false;
}
