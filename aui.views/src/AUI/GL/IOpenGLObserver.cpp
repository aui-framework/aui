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

#include "IOpenGLObserver.h"

namespace {
_<gl::IOpenGLObserver>& observer() {
    static _<gl::IOpenGLObserver> instance;
    return instance;
}
}   // namespace

const _<gl::IOpenGLObserver>& gl::IOpenGLObserver::current() noexcept { return observer(); }

void gl::IOpenGLObserver::setCurrent(_<IOpenGLObserver> value) { observer() = std::move(value); }
