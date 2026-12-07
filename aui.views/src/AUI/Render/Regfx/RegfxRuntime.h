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

#include <memory>
#include <regfx/backend.hpp>
#include <regfx/context.hpp>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Common/AString.h>
#include <AUI/Traits/values.h>

class RegfxTextEngine;

/**
 * @brief State shared by every window drawn by the regfx renderer: the GPU device and the regfx context (shader
 * programs, texture and pipeline caches).
 * @details
 * Created by the rendering context of the first window; later windows join it (see RegfxBackend::shared()).
 *
 * Frames are synchronous: a frame is submitted and waited for before the next one is recorded, so the transient
 * buffers of the context can be recycled right after.
 */
class RegfxRuntime : public aui::noncopyable {
public:
    ~RegfxRuntime();

    /**
     * @brief Makes the native context of the device current until the returned object is destroyed.
     */
    using ContextScope = std::shared_ptr<void> (*)();

    /**
     * @param keepAlive something the device depends on (i.e., the native API's device), destroyed after it
     * @param contextScope for devices whose context is not always current (GTK): GPU resources are released under it
     * @throws AException if the shaders can't be loaded.
     */
    static _<RegfxRuntime> make(std::unique_ptr<regfx::Device> device, std::shared_ptr<void> keepAlive = nullptr,
                                ContextScope contextScope = nullptr);

    [[nodiscard]]
    regfx::Device& device() noexcept {
        return *mDevice;
    }

    [[nodiscard]]
    regfx::Context& context() noexcept {
        return *mContext;
    }

    /**
     * @brief Hold the result while releasing GPU resources outside of a frame.
     */
    [[nodiscard]]
    std::shared_ptr<void> contextScope() const {
        return mContextScope ? mContextScope() : nullptr;
    }

    /**
     * @brief Fonts, shaping and the glyph atlas of regfx.
     */
    [[nodiscard]]
    RegfxTextEngine& text() noexcept {
        return *mText;
    }

    /**
     * @brief Submits the command buffer to the graphics queue and waits until it's executed.
     */
    void submit(regfx::CommandBuffer& commandBuffer);

    /**
     * @brief Recycles the per-frame resources of the context. Call after submit.
     */
    void endFrame();

private:
    RegfxRuntime(std::unique_ptr<regfx::Device> device, std::shared_ptr<void> keepAlive, ContextScope contextScope);

    ContextScope mContextScope;

    // destruction order matters: the context goes first, keepAlive is the last
    std::shared_ptr<void> mKeepAlive;
    std::unique_ptr<regfx::Device> mDevice;
    std::unique_ptr<regfx::Context> mContext;
    regfx::Arc<regfx::Fence> mFence;
    std::unique_ptr<RegfxTextEngine> mText;
};
