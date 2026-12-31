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

#include "RegfxD3D12.h"

#include <AUI/Common/AException.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/ARenderingContextOptions.h>

#if AUI_PLATFORM_WIN && defined(REGFX_GPU_D3D12)
#include <regfx/backend_d3d12.hpp>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <array>

using Microsoft::WRL::ComPtr;

namespace {
static const ALogCategory LOG_TAG { "RegfxD3D12" };
constexpr UINT BUFFER_COUNT = 2;
constexpr DXGI_FORMAT FORMAT = DXGI_FORMAT_B8G8R8A8_UNORM;

// the device and the queue are shared by windows. Destroyed after the RegfxRuntime that uses them.
struct DeviceHolder {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
};
_weak<RegfxRuntime> gRuntimeWeak;
_weak<DeviceHolder> gHolderWeak;

bool isRemoved(HRESULT hr) {
    return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG ||
           hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
}

bool isRemoved(const DeviceHolder& holder) {
    return !holder.device || holder.device->GetDeviceRemovedReason() != S_OK;
}
}   // namespace

struct RegfxD3D12Presenter::Impl {
    _<DeviceHolder> holder;
    ComPtr<IDXGISwapChain3> swapChain;
    std::array<regfx::Arc<regfx::Texture>, BUFFER_COUNT> buffers;
    glm::uvec2 size { 0, 0 };
    bool acquired = false;
    bool lost = false;
};

RegfxD3D12Presenter::RegfxD3D12Presenter() : mImpl(std::make_unique<Impl>()) {}

RegfxD3D12Presenter::~RegfxD3D12Presenter() {
    if (mRuntime) {
        // the GPU may still use the buffers (regfx doesn't wait for a lost device)
        mRuntime->device().getGraphicsQueue()->waitIdle();
    }
    mImpl->buffers = {};
}

_unique<RegfxD3D12Presenter> RegfxD3D12Presenter::make(void* hwnd) {
    auto result = _unique<RegfxD3D12Presenter>(new RegfxD3D12Presenter);
    auto& impl = *result->mImpl;

    impl.holder = gHolderWeak.lock();
    if (impl.holder && isRemoved(*impl.holder)) {
        // windows that didn't notice the loss yet still hold the old device: this one gets a new one
        impl.holder = nullptr;
        gRuntimeWeak.reset();
    }
    if (!impl.holder) {
        auto holder = std::make_shared<DeviceHolder>();
        HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&holder->device));
        if (FAILED(hr)) {
            throw AException("regfx: D3D12CreateDevice failed: 0x{:x}"_format(static_cast<unsigned long>(hr)));
        }
        D3D12_COMMAND_QUEUE_DESC desc = {};
        desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        hr = holder->device->CreateCommandQueue(&desc, IID_PPV_ARGS(&holder->queue));
        if (FAILED(hr)) {
            throw AException("regfx: CreateCommandQueue failed: 0x{:x}"_format(static_cast<unsigned long>(hr)));
        }
        impl.holder = holder;
        gHolderWeak = holder;
    }

    if (auto runtime = gRuntimeWeak.lock(); runtime && !runtime->device().isLost()) {
        result->mRuntime = std::move(runtime);
    } else {
        std::unique_ptr<regfx::Device> device(
            regfx::DX12Device::Create(impl.holder->device.Get(), impl.holder->queue.Get()));
        result->mRuntime = RegfxRuntime::make(std::move(device), impl.holder);
        gRuntimeWeak = result->mRuntime;
    }

    ComPtr<IDXGIFactory4> factory;
    HRESULT hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        throw AException("regfx: CreateDXGIFactory2 failed: 0x{:x}"_format(static_cast<unsigned long>(hr)));
    }
    RECT rect {};
    GetClientRect(static_cast<HWND>(hwnd), &rect);
    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = std::max<LONG>(1, rect.right - rect.left);
    desc.Height = std::max<LONG>(1, rect.bottom - rect.top);
    desc.Format = FORMAT;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = BUFFER_COUNT;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    ComPtr<IDXGISwapChain1> sc1;
    hr = factory->CreateSwapChainForHwnd(impl.holder->queue.Get(), static_cast<HWND>(hwnd), &desc, nullptr, nullptr, &sc1);
    if (FAILED(hr) || FAILED(sc1.As(&impl.swapChain))) {
        throw AException("regfx: unable to create a swapchain: 0x{:x}"_format(static_cast<unsigned long>(hr)));
    }
    factory->MakeWindowAssociation(static_cast<HWND>(hwnd), DXGI_MWA_NO_ALT_ENTER);
    impl.size = { desc.Width, desc.Height };
    aui::logger().info(LOG_TAG) << "regfx (Direct3D 12) is ready";
    return result;
}

regfx::Arc<regfx::Texture> RegfxD3D12Presenter::acquire(glm::uvec2 size) {
    auto& i = *mImpl;
    if (size.x == 0 || size.y == 0 || isLost()) {
        return nullptr;
    }
    if (size != i.size) {
        mRuntime->device().getGraphicsQueue()->waitIdle();
        i.buffers = {};
        if (const HRESULT hr = i.swapChain->ResizeBuffers(BUFFER_COUNT, size.x, size.y, FORMAT, 0); FAILED(hr)) {
            if (isRemoved(hr)) {
                i.lost = true;
            }
            return nullptr;
        }
        i.size = size;
    }
    const UINT index = i.swapChain->GetCurrentBackBufferIndex();
    if (index >= i.buffers.size()) {
        return nullptr;
    }
    if (!i.buffers[index]) {
        ComPtr<ID3D12Resource> resource;
        if (FAILED(i.swapChain->GetBuffer(index, IID_PPV_ARGS(&resource)))) {
            return nullptr;
        }
        i.buffers[index] = static_cast<regfx::DX12Device&>(mRuntime->device()).wrapFramebuffer(resource.Get());
    }
    i.acquired = true;
    return i.buffers[index];
}

void RegfxD3D12Presenter::present() {
    auto& i = *mImpl;
    if (!i.acquired) {
        return;
    }
    i.acquired = false;
    if (isLost()) {
        return;
    }
    const HRESULT hr = i.swapChain->Present(mVsync ? 1 : 0, 0);
    if (FAILED(hr)) {
        if (isRemoved(hr)) {
            i.lost = true;
            aui::logger().err(LOG_TAG) << "The device was removed (Present: 0x"
                                  << AString::numberHex(static_cast<int>(hr)) << ", reason: 0x"
                                  << AString::numberHex(static_cast<int>(i.holder->device->GetDeviceRemovedReason()))
                                  << "); making it anew";
        } else {
            aui::logger().warn(LOG_TAG) << "Present failed: 0x" << AString::numberHex(static_cast<int>(hr));
        }
    }
}

bool RegfxD3D12Presenter::isLost() const {
    auto& i = *mImpl;
    return i.lost || isRemoved(*i.holder) || mRuntime->device().isLost();
}

#else

struct RegfxD3D12Presenter::Impl {};
RegfxD3D12Presenter::RegfxD3D12Presenter() = default;
RegfxD3D12Presenter::~RegfxD3D12Presenter() = default;
_unique<RegfxD3D12Presenter> RegfxD3D12Presenter::make(void*) {
    throw AException("regfx: Direct3D 12 is not available on this platform");
}
regfx::Arc<regfx::Texture> RegfxD3D12Presenter::acquire(glm::uvec2) {
    return nullptr;
}
void RegfxD3D12Presenter::present() {}
bool RegfxD3D12Presenter::isLost() const {
    return false;
}

#endif
