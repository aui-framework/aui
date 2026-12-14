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
#include <AUI/View/AView.h>
#include <glm/glm.hpp>

class AWindow;

/**
 * @brief Capture of a frame as `ACanvas` calls, which any renderer on any computer can play.
 * @details
 * Unlike [aui::gntrace], which records what one renderer asked of OpenGL, this records what the views asked of the
 * canvas, so the same frame can be drawn by ARender, regfx, etc. and compared.
 *
 * ```
 * <time>.canvastrace/
 *   frame.json          the calls, one per line of "commands"
 *   textures/N.png      textures the calls draw with
 *   fonts/N             fonts of the text, as the application loaded them
 *   reference.png       the frame of the application
 * ```
 *
 * What a canvas can't describe is missing: raw OpenGL of `ACanvas::enqueueGlCallback` and custom shader brushes.
 * Both are counted in "unsupported" of frame.json.
 */
namespace aui::canvastrace {

/**
 * @brief Makes renderers keep what a capture needs. Call it before the first window is created
 * ([ARemoteDebug::start] does).
 */
API_AUI_DEV_EXTRAS void enable();

/**
 * @brief Captures the next frame the window draws (it is asked to redraw). Needs enable().
 * @param window window to capture
 * @param directory folder to create the trace in; empty: a new one in the working directory
 * @return the folder of the trace
 */
API_AUI_DEV_EXTRAS AFuture<APath> captureFrame(AWindow& window, APath directory = {});

/**
 * @brief A captured frame.
 */
class API_AUI_DEV_EXTRAS Trace {
public:
    /**
     * @param directory a .canvastrace folder
     * @throws AException if it can't be read
     */
    static _<Trace> load(const APath& directory);

    ~Trace();

    /**
     * @return size of the frame in pixels
     */
    [[nodiscard]]
    glm::uvec2 size() const noexcept;

    /**
     * @return renderer of the application the frame was captured from, i.e., "regfx / Vulkan"
     */
    [[nodiscard]]
    const AString& capturedWith() const noexcept;

    /**
     * @brief Draws the frame at the origin of the canvas.
     */
    void play(ARenderContext context);

    /**
     * @return a view that draws the frame. It has to be at the left top corner of a window of size() pixels.
     */
    static _<AView> view(_<Trace> trace);

private:
    struct Impl;
    _unique<Impl> mImpl;

    explicit Trace(_unique<Impl> impl);
};

}   // namespace aui::canvastrace
