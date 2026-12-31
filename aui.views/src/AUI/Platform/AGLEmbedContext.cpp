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
// Created by Alex2772 on 1/24/2022.
//

#include "AGLEmbedContext.h"

#include <AUI/GL/gl.h>
#include <AUI/Common/AException.h>
#include <AUI/Thread/AThread.h>
#if AUI_REGFX
#include "Regfx/RegfxExternalGLContext.h"
#endif

AGLEmbedContext::AGLEmbedContext() = default;

AGLEmbedContext::~AGLEmbedContext() = default;

void AGLEmbedContext::init(gl::LoadProc loader) {
#if AUI_REGFX
    windowInit(std::make_unique<RegfxExternalGLContext>(loader, true));
#else
    throw AException("AGLEmbedContext: AUI is built without AUI_REGFX");
#endif
}

void AGLEmbedContext::render() {
    windowMakeCurrent();
    AThread::processMessages();
    windowRender();
    resetGLState();
}

void AGLEmbedContext::resetGLState() {
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}
