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

// metal-cpp's implementation: must be defined in exactly one translation unit
#define NS_PRIVATE_IMPLEMENTATION
#define CA_PRIVATE_IMPLEMENTATION
#define MTL_PRIVATE_IMPLEMENTATION
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <QuartzCore/QuartzCore.hpp>

#include "RegfxMetalMacOS.h"

#include <regfx/backend_metal.hpp>
#include <AUI/Common/AException.h>

/// The Metal device and queue are shared by windows.
struct RegfxMetalMacOS::Holder {
    MTL::Device* device = nullptr;
    MTL::CommandQueue* queue = nullptr;
    ~Holder() {
        if (queue) queue->release();
        if (device) device->release();
    }
};

namespace {
_weak<RegfxMetalMacOS::Holder> gHolderWeak;
_weak<RegfxRuntime> gRuntimeWeak;
}   // namespace

RegfxMetalMacOS::RegfxMetalMacOS() {
    mHolder = gHolderWeak.lock();
    if (!mHolder) {
        mHolder = std::make_shared<Holder>();
        mHolder->device = MTL::CreateSystemDefaultDevice();
        if (!mHolder->device) {
            throw AException("regfx: no Metal device");
        }
        mHolder->queue = mHolder->device->newCommandQueue();
        gHolderWeak = mHolder;
    }
    mRuntime = gRuntimeWeak.lock();
    if (!mRuntime) {
        std::unique_ptr<regfx::MetalDevice> device(regfx::MetalDevice::Create());
        if (!device) {
            throw AException("regfx: unable to create a Metal device");
        }
        device->init(mHolder->device, mHolder->queue);
        mRuntime = RegfxRuntime::make(std::move(device), mHolder);
        gRuntimeWeak = mRuntime;
    }
    mDevice = static_cast<regfx::MetalDevice*>(&mRuntime->device());
}

RegfxMetalMacOS::~RegfxMetalMacOS() = default;

void* RegfxMetalMacOS::device() const noexcept { return mHolder->device; }

void* RegfxMetalMacOS::queue() const noexcept { return mHolder->queue; }

regfx::Arc<regfx::Texture> RegfxMetalMacOS::wrapSurface(void* texture, glm::uvec2 size) {
    return mDevice->wrapSurface(static_cast<MTL::Texture*>(texture), { size.x, size.y });
}
