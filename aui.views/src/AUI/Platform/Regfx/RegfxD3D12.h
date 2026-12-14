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

#include <AUI/Common/SharedPtr.h>
#include <AUI/Render/Regfx/RegfxRuntime.h>
#include <glm/glm.hpp>

/**
 * @brief Direct3D 12 device shared by windows (see RegfxRuntime) and the swapchain of a window.
 * @note Not verified on hardware: written without access to Windows.
 */
class RegfxD3D12Presenter {
public:
    /**
     * @param hwnd window handle (HWND)
     * @throws AException if Direct3D 12 is unavailable
     */
    static _unique<RegfxD3D12Presenter> make(void* hwnd);

    ~RegfxD3D12Presenter();

    [[nodiscard]]
    const _<RegfxRuntime>& runtime() const noexcept {
        return mRuntime;
    }

    /**
     * @return the back buffer to draw to; null if the window can't be drawn right now
     */
    regfx::Arc<regfx::Texture> acquire(glm::uvec2 size);

    void present();

    /**
     * @brief The device was removed (a TDR, a driver update, the adapter unplugged).
     * @details
     * Nothing can be drawn with this presenter anymore: destroy it and make a new one (RegfxRenderingContextWin32 does
     * that at the beginning of the next frame). The new one gets a new device and a new RegfxRuntime. Raster textures
     * survive that (regfx uploads them again); render targets of the old runtime are skipped by RegfxCanvas.
     */
    [[nodiscard]]
    bool isLost() const;

    void setVsync(bool enabled) noexcept {
        mVsync = enabled;
    }

    [[nodiscard]]
    bool vsync() const noexcept {
        return mVsync;
    }

private:
    struct Impl;
    RegfxD3D12Presenter();
    _unique<Impl> mImpl;
    _<RegfxRuntime> mRuntime;
    bool mVsync = true;
};
