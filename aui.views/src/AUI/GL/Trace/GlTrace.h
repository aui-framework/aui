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
#include <AUI/Views.h>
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
 *   textures/, buffers/, shaders/
 *   debugee-reference.png      the frame of the application
 *   draws/NNNN.png             the target after each draw (optional)
 * ```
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
};

/**
 * Installs the hooks that live with the context (shader sources, labels, debug groups). Call after glad is loaded.
 */
API_AUI_VIEWS void installPermanentHooks();

/**
 * Captures the next frame the window draws (it is asked to redraw). The future gets the folder of the trace.
 */
API_AUI_VIEWS AFuture<APath> captureFrame(AWindow& window, CaptureOptions options);

/**
 * From the rendering context: the frame begins; framebufferSize is the size of the default framebuffer in pixels.
 */
API_AUI_VIEWS void beginFrame(glm::uvec2 framebufferSize);

/**
 * From the rendering context: the frame is in the default framebuffer, right before the swap.
 */
API_AUI_VIEWS void endFrame();

}   // namespace aui::gntrace
