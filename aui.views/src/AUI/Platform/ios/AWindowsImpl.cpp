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


#include "AUI/GL/gl.h"
#include "AUI/GL/GLDebug.h"
#include "AUI/Common/AString.h"
#include "AUI/Platform/AWindow.h"
#include "AUI/Platform/ios/RenderScale.h"
#include "AUI/Render/IRenderer.h"

#include <glm/gtc/matrix_transform.hpp>


#include "AUI/Util/ARandom.h"
#include "AUI/GL/State.h"
#include "AUI/Thread/AThread.h"
#include "AUI/GL/OpenGLRenderer.h"
#include "AUI/Platform/APlatform.h"
#include "AUI/Platform/OpenGLRenderingContext.h"

#include <chrono>
#include <AUI/Logging/ALogger.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Traits/memory.h>
#include <AUI/Traits/strings.h>

#include <AUI/Action/AMenu.h>
#include <AUI/Util/AViewProfiler.h>



AWindow::~AWindow() {
    destroyNativeWindow();
}


void AWindow::setResizable(bool resizable) {
    // the window is the surface of the application.
}

bool AWindow::isResizable() const { return false; }

bool AWindow::hasNativeWindowControls() const { return false; }

bool AWindow::hasNativeWindowTitle() const { return false; }

bool AWindow::captionPressed(const APointerPressedEvent&) { return false; }

void AWindow::setTitleImpl(const AString& title) {}

void AWindow::restore() {

}

void AWindow::minimize() {
}

bool AWindow::isMinimized() const {
    return false;
}

void AWindow::showImpl() {
    if (!getWindowManager().mWindows.contains(_cast<AWindow>(aui::ptr::shared_from_this(this)))) {
        getWindowManager().mWindows << _cast<AWindow>(aui::ptr::shared_from_this(this));
    }
    try {
        mSelfHolder = _cast<AWindow>(aui::ptr::shared_from_this(this));
    } catch (...) {
        mSelfHolder = nullptr;
    }
    AThread::current() << [&]() {
        redraw();
    };

    emit shown();
}
bool AWindow::isMaximized() const {
    return false;
}

void AWindow::maximize() {

}

glm::ivec2 AWindow::getWindowPosition() const {
    return {0, 0};
}


void AWindow::flagRedraw() {
    mRedrawFlag = true;
}

float AWindow::fetchDpiFromSystem() const {
    return aui::detail::getMainScreenScale();
}

void AWindow::setGeometry(int x, int y, int width, int height) {
    AViewContainer::setPosition({x, y});
    AViewContainer::setSize({width, height});

}

glm::ivec2 AWindow::mapPosition(const glm::ivec2& position) {
    return position - getWindowPosition();
}
glm::ivec2 AWindow::unmapPosition(const glm::ivec2& position) {
    return position + getWindowPosition();
}


void AWindow::setIcon(const AImage& image) {
}

void AWindow::hideImpl() {
}

void AWindow::activate(const AString&) {
    show();
}

void AWindow::blockUserInput(bool blockUserInput) {

}

extern "C" void _aui_ios_redraw();

void AWindowManager::notifyProcessMessages() {
    _aui_ios_redraw();
}

void AWindowManager::loop() {

}


void AWindow::allowDragNDrop() {

}

void AWindow::showTouchscreenKeyboardImpl() {

}

void AWindow::hideTouchscreenKeyboardImpl() {

}

void AWindow::moveToCenter() {

}

extern "C" void _aui_ios_setMobileScreenOrientation(AScreenOrientation orientation);

void AWindow::setMobileScreenOrientation(AScreenOrientation screenOrientation) {
    _aui_ios_setMobileScreenOrientation(screenOrientation);
}

_unique<AImeConnection::IServer> AWindow::createImeServer(const _<AImeConnection>& connection) { return nullptr; }
