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
#include <deque>
#include <vector>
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
 * The CPU doesn't wait for the GPU to finish a frame: up to FRAMES_IN_FLIGHT frames are queued, and the CPU only waits
 * (in endFrame()) for the frame whose slot of the transient buffers of the context comes round. Every submit is
 * guarded by its own fence for that.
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
     * @brief How many frames the GPU may be behind the CPU. Equals to the number of slots of the transient buffers of
     * regfx (TRANSIENT_FRAME_SLOTS): a slot is written again after FRAMES_IN_FLIGHT calls of endFrame().
     */
    static constexpr unsigned FRAMES_IN_FLIGHT = 3;

    /**
     * @brief A command buffer to record into, not used by the GPU anymore. Give it back with submit().
     * @details
     * A command buffer is not recorded again before the GPU is done with its previous submit: Direct3D 12 and Vulkan
     * reset the memory of the commands when the recording begins.
     */
    [[nodiscard]]
    regfx::Arc<regfx::CommandBuffer> commandBuffer();

    /**
     * @brief Submits the command buffer to the graphics queue. Doesn't wait for it to be executed.
     * @details
     * The runtime keeps the command buffer until the GPU is done with it, then commandBuffer() returns it again.
     *
     * Several command buffers may be submitted within a frame (i.e., before a GL callback); they share the slot of the
     * transient buffers and are not separated by endFrame().
     */
    void submit(regfx::Arc<regfx::CommandBuffer> commandBuffer);

    /**
     * @brief Ends the frame: recycles the per-frame resources of the context. Call after submit.
     * @details
     * Waits for the frame that used the slot of the transient buffers which comes round (FRAMES_IN_FLIGHT - 1 frames
     * back), which usually is long finished.
     */
    void endFrame();

    /**
     * @brief Waits until the GPU is done with everything submitted. For places where the CPU needs the result (reading
     * a texture back).
     */
    void waitIdle();

private:
    RegfxRuntime(std::unique_ptr<regfx::Device> device, std::shared_ptr<void> keepAlive, ContextScope contextScope);

    ContextScope mContextScope;

    // destruction order matters: the context goes first, keepAlive is the last
    std::shared_ptr<void> mKeepAlive;
    std::unique_ptr<regfx::Device> mDevice;
    std::unique_ptr<regfx::Context> mContext;
    struct InFlight {
        regfx::Arc<regfx::Fence> fence;
        regfx::Arc<regfx::CommandBuffer> commandBuffer;
        uint64_t frame;   // the value of mFrame at the submit
    };
    std::deque<InFlight> mInFlight;   // in the order of submits
    std::vector<regfx::Arc<regfx::Fence>> mFreeFences;
    std::vector<regfx::Arc<regfx::CommandBuffer>> mFreeCommandBuffers;
    uint64_t mFrame = 0;   // the number of endFrame() calls
    std::unique_ptr<RegfxTextEngine> mText;

    /// Waits for the submits of frames up to the given one.
    void waitFrames(uint64_t lastFrame);

    /// Takes the oldest submit (finished) off mInFlight and keeps its fence and command buffer for reuse.
    void recycleFront();
};
