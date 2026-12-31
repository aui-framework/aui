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

#include <AUI/IO/APath.h>
#include <AUI/Thread/AFuture.h>
#include <AUI/api.h>
#include <glm/glm.hpp>

class AWindow;

/**
 * gntrace: capture of an OpenGL frame into a folder that is a replay program.
 *
 * Every GL call of the process goes through glad's function pointers. For the captured frame, they are replaced with
 * hooks that write each call to `trace.h` as a C++ statement and call the driver. Objects the frame uses are written
 * with their state from before the frame (textures to png when it holds them, everything else to .bin), so the folder
 * builds into a program that draws the same frame:
 *
 * ```
 * <time>.gntrace/
 *   CMakeLists.txt, main.cpp   replay host (SDL3)
 *   functions.h                the GL functions the trace calls
 *   trace.h                    traceSetup(): objects and state before the frame; traceFrame(): the frame
 *   timeline.csv               the moment of each call and debug group, the time until the next one and of waits
 *   textures/, buffers/, shaders/
 *   debugee-reference.png      the frame of the application
 *   draws/NNNN.png             the target after each draw (optional)
 * ```
 *
 * Each call of the frame has its moment in the comment (`// @ 1.234 ms`): the time of the application from the
 * beginning of the frame, without the time gntrace spends on recording. The stretches between the calls show where the
 * frame does no GL (the work of the application, a blocking call), and waits on sync objects (glClientWaitSync) have
 * their duration (`took`). The header of trace.h names the longest stretches. The hooks themselves still cost some
 * time per call, so the total of a frame with many calls is longer than without capture; the stretches are not.
 *
 * `cmake -B build && cmake --build build && build/replay` draws the frame and compares it with debugee-reference.png
 * and the snapshots of draws, naming the first draw that differs.
 */
namespace aui::gntrace {

struct CaptureOptions {
    /**
     * Folder to create the trace in.
     */
    APath directory;

    /**
     * Read the target back after each draw into draws/. Slow; lets the replay find the first draw that differs.
     */
    bool drawSnapshots = false;

    /**
     * Number of consecutive frames to capture. With more than one, each frame is a trace of its own in
     * `directory/frame-NNN`, replayable alone. For a frame whose moment can't be hit exactly (a window that opens a few
     * frames after the key press, a texture that is rendered once): start the capture and do the action right away.
     */
    std::size_t frames = 1;
};

/**
 * Lets gntrace watch the GL context and the frames of the renderer (see `gl::IOpenGLObserver`). [ARemoteDebug::start]
 * calls it. Shader sources are known for shaders compiled after that: call it before the first window is created.
 */
API_AUI_DEV_EXTRAS void enable();

/**
 * Captures the next `options.frames` frames the window draws (it is asked to redraw each). The future gets the folder
 * of the trace, after the last frame. Needs `enable()`.
 */
API_AUI_DEV_EXTRAS AFuture<APath> captureFrame(AWindow& window, CaptureOptions options);

}   // namespace aui::gntrace
