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


#include <jni.h>
#include <AUI/Thread/AThread.h>
#include <AUI/Platform/AWindow.h>
#include "EditorDraft.h"
#include <AUI/JNI/Converter.h>
#include <AUI/Util/kAUI.h>
#include <AUI/Logging/ALogger.h>
#include <unordered_map>

// Only accessed from Android's UI thread. A pointer ID can be reused by the next gesture.
static std::unordered_map<jint, glm::ivec2> fingerPositions;

static void runOnGLThread(std::function<void()> callback) {
    AUI_NULLSAFE(ASurface::current())->getThread()->enqueue(std::move(callback));
}

extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handleRedraw(JNIEnv *env, jclass clazz) {
    AUI_NULLSAFE(AThread::current()->getCurrentEventLoop())->loop();
    AUI_NULLSAFE(dynamic_cast<AWindow*>(ASurface::current()))->AWindow::redraw();
}

extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handleResize(JNIEnv *env, jclass clazz, jint width, jint height) {
    runOnGLThread([=] {
        if (auto window = ASurface::current()) {
            window->onResize(width, height);
            window->updateDpi();
        }
    });
}

extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handleSafeAreaInsets(JNIEnv *env, jclass clazz, jint left, jint top, jint right,
                                                         jint bottom) {
    runOnGLThread([=] {
        if (auto window = dynamic_cast<AWindow*>(ASurface::current())) {
            window->safeAreaInsets = ABoxFields { .left = left, .right = right, .top = top, .bottom = bottom };
        }
    });
}

extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handleLongPress(JNIEnv *env, jclass clazz, jfloat x, jfloat y) {
    runOnGLThread([=] {
        AUI_NULLSAFE(ASurface::current())->onGesture({x, y}, ALongPressEvent{});
    });
}

extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handlePointerButtonDown(JNIEnv *env, jclass clazz, jfloat x,
                                                          jfloat y, jint pointerId) {
    fingerPositions[pointerId] = glm::ivec2(x, y);
    runOnGLThread([=] {
        AUI_NULLSAFE(ASurface::current())->onPointerPressed({{x, y}, APointerIndex::finger(pointerId)});
    });
}
extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handlePointerButtonUp(JNIEnv *env, jclass clazz, jfloat x,
                                                        jfloat y, jint pointerId) {
    fingerPositions.erase(pointerId);
    runOnGLThread([=] {
        AUI_NULLSAFE(ASurface::current())->onPointerReleased({{x, y}, APointerIndex::finger(pointerId)});
    });
}


extern "C" JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_cancelPointerInput(JNIEnv*, jclass) {
    fingerPositions.clear();
    runOnGLThread([] { AUI_NULLSAFE(ASurface::current())->cancelPointerInput(); });
}

extern "C"
JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_handlePointerMove(JNIEnv *env, jclass clazz, jfloat x,
                                                    jfloat y, jint pointerId) {
    // android sends move events for all fingers even if just one finger moved.
    glm::ivec2 currentValue{x, y};
    auto finger = fingerPositions.find(pointerId);
    if (finger == fingerPositions.end() || finger->second == currentValue) {
        return;
    }
    finger->second = currentValue;

    runOnGLThread([=] {
        AUI_NULLSAFE(ASurface::current())->onPointerMove(currentValue, {APointerIndex::finger(pointerId)});
    });
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_github_aui_android_AuiView_handleKey(
    JNIEnv*, jclass, jint keyCode, jint codePoint, jboolean down, jboolean repeat) {
    const auto key = AInput::fromNative(keyCode);
    const bool text = (codePoint >= 0x20 && codePoint != 0x7f) || codePoint == '\n';
    if (key == AInput::UNKNOWN && !text) {
        return JNI_FALSE;
    }
    runOnGLThread([=] {
        auto surface = ASurface::current();
        if (!surface) {
            return;
        }
        if (key != AInput::UNKNOWN) {
            if (!down) {
                surface->onKeyUp(key);
            } else if (repeat) {
                surface->onKeyRepeat(key);
            } else {
                surface->onKeyDown(key);
            }
        }
        if (down && text) {
            surface->onCharEntered(static_cast<char32_t>(codePoint));
        }
    });
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_github_aui_android_AuiView_replaceDraft(JNIEnv*, jclass, jstring previous, jstring text) {
    auto decode = [](jstring value) {
        return AString(aui::jni::Converter<AString>::fromJni(value)).toUtf32();
    };
    runOnGLThread([previous = decode(previous), text = decode(text)] {
        if (auto surface = ASurface::current()) {
            aui::detail::replaceDraft(*surface, previous, text);
        }
    });
}
