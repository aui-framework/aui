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

#include <glm/glm.hpp>
#include <AUI/Common/SharedPtr.h>
#include <AUI/Render/Regfx/RegfxRuntime.h>

namespace regfx {
class MetalDevice;
}

/**
 * @brief The Metal side of RegfxRenderingContextMacOS.
 * @details
 * metal-cpp declares Foundation's globals (NSBundleDidLoadNotification, NSCocoaErrorDomain, ...) as C++ objects, so it
 * can't share a translation unit with <Cocoa/Cocoa.h>. The Objective-C side passes Metal objects as `void*`
 * (`id<MTLDevice>`, `id<MTLCommandQueue>`, `id<MTLTexture>`; toll-free with metal-cpp's types).
 */
class RegfxMetalMacOS {
public:
    struct Holder;

    /**
     * @brief Takes the device, the queue and the runtime shared by windows, creating them if needed.
     */
    RegfxMetalMacOS();
    ~RegfxMetalMacOS();

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @return id<MTLDevice>
     */
    [[nodiscard]]
    void* device() const noexcept;

    /**
     * @return id<MTLCommandQueue>
     */
    [[nodiscard]]
    void* queue() const noexcept;

    /**
     * @param texture id<MTLTexture> of a drawable.
     */
    regfx::Arc<regfx::Texture> wrapSurface(void* texture, glm::uvec2 size);

private:
    _<Holder> mHolder;
    _<RegfxRuntime> mRuntime;
    regfx::MetalDevice* mDevice = nullptr;
};
