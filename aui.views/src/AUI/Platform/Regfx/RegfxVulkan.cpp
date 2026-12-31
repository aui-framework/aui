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


#include "RegfxVulkan.h"

#include <AUI/Common/AException.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <regfx/backend_vulkan.hpp>
#include <algorithm>
#include <cstring>
#if AUI_PLATFORM_WIN
#include <AUI/Platform/win32/Win32Util.h>
#else
#include <dlfcn.h>
#endif

static const ALogCategory LOG_TAG { "RegfxVulkan" };

namespace {

#define AUI_VK_FUNCTIONS(X)                       \
    X(vkCreateDevice)                             \
    X(vkDestroyDevice)                            \
    X(vkDestroyInstance)                          \
    X(vkEnumeratePhysicalDevices)                 \
    X(vkGetPhysicalDeviceProperties)              \
    X(vkGetPhysicalDeviceQueueFamilyProperties)   \
    X(vkGetPhysicalDeviceFeatures2)               \
    X(vkEnumerateDeviceExtensionProperties)       \
    X(vkGetDeviceQueue)                           \
    X(vkDeviceWaitIdle)                           \
    X(vkCreateFence)                              \
    X(vkDestroyFence)                             \
    X(vkResetFences)                              \
    X(vkWaitForFences)                            \
    X(vkDestroySurfaceKHR)                        \
    X(vkGetPhysicalDeviceSurfaceSupportKHR)       \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)  \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)       \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)  \
    X(vkCreateSwapchainKHR)                       \
    X(vkDestroySwapchainKHR)                      \
    X(vkGetSwapchainImagesKHR)                    \
    X(vkAcquireNextImageKHR)                      \
    X(vkQueuePresentKHR)

struct Functions {
#define X(name) PFN_##name name = nullptr;
    AUI_VK_FUNCTIONS(X)
#undef X
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
    PFN_vkCreateInstance vkCreateInstance = nullptr;
};

#if AUI_PLATFORM_WIN
void* loadSymbol(void* library, const char* name) {
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
}
void closeLibrary(void* library) {
    FreeLibrary(static_cast<HMODULE>(library));
}
#else
void* loadSymbol(void* library, const char* name) {
    return dlsym(library, name);
}
void closeLibrary(void* library) {
    dlclose(library);
}
#endif

/**
 * @brief Instance + device. Shared by all windows.
 */
struct VulkanDevice {
    void* library = nullptr;
    Functions f;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t family = 0;
    VkQueue queue = VK_NULL_HANDLE;

    ~VulkanDevice() {
        if (device) f.vkDestroyDevice(device, nullptr);
        if (instance) f.vkDestroyInstance(instance, nullptr);
        if (library) closeLibrary(library);
    }
};

void loadInstanceFunctions(Functions& f, VkInstance instance) {
#define X(name) f.name = reinterpret_cast<PFN_##name>(f.vkGetInstanceProcAddr(instance, #name));
    AUI_VK_FUNCTIONS(X)
#undef X
}

_weak<VulkanDevice> gDeviceWeak;
_weak<RegfxRuntime> gRuntimeWeak;

_<VulkanDevice> createDevice(const RegfxVulkanSurfaceFactory& factory, regfx::VKDevice*& regfxDevice) {
    auto d = _new<VulkanDevice>();
#if AUI_PLATFORM_WIN
    d->library = LoadLibraryA("vulkan-1.dll");
#else
    for (const char* name : { "libvulkan.so.1", "libvulkan.so" }) {
        d->library = dlopen(name, RTLD_NOW | RTLD_LOCAL);
        if (d->library) break;
    }
#endif
    if (!d->library) {
        throw AException("Vulkan loader is not found");
    }
    d->f.vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(loadSymbol(d->library, "vkGetInstanceProcAddr"));
    if (!d->f.vkGetInstanceProcAddr) {
        throw AException("vkGetInstanceProcAddr is not found");
    }
    d->f.vkCreateInstance =
        reinterpret_cast<PFN_vkCreateInstance>(d->f.vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance"));

    VkApplicationInfo app { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "AUI";
    app.pEngineName = "AUI";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = uint32_t(factory.instanceExtensions.size());
    ici.ppEnabledExtensionNames = factory.instanceExtensions.data();
    if (auto r = d->f.vkCreateInstance(&ici, nullptr, &d->instance); r != VK_SUCCESS) {
        throw AException("vkCreateInstance failed: {}"_format(int(r)));
    }
    loadInstanceFunctions(d->f, d->instance);

    uint32_t count = 0;
    d->f.vkEnumeratePhysicalDevices(d->instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    d->f.vkEnumeratePhysicalDevices(d->instance, &count, devices.data());

    // prefer discrete GPUs
    std::stable_sort(devices.begin(), devices.end(), [&](VkPhysicalDevice a, VkPhysicalDevice b) {
        VkPhysicalDeviceProperties pa, pb;
        d->f.vkGetPhysicalDeviceProperties(a, &pa);
        d->f.vkGetPhysicalDeviceProperties(b, &pb);
        return (pa.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) >
               (pb.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU);
    });
    for (auto candidate : devices) {
        uint32_t qCount = 0;
        d->f.vkGetPhysicalDeviceQueueFamilyProperties(candidate, &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> queues(qCount);
        d->f.vkGetPhysicalDeviceQueueFamilyProperties(candidate, &qCount, queues.data());
        for (uint32_t i = 0; i < qCount; ++i) {
            if (!(queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            if (factory.supportsPresentation &&
                !factory.supportsPresentation(d->instance, candidate, i, d->f.vkGetInstanceProcAddr)) {
                continue;
            }
            d->physicalDevice = candidate;
            d->family = i;
            break;
        }
        if (d->physicalDevice) break;
    }
    if (!d->physicalDevice) {
        throw AException("no Vulkan device with presentation support");
    }

    float priority = 1.f;
    VkDeviceQueueCreateInfo qci { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qci.queueFamilyIndex = d->family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;

    const char* extensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    // enable everything the device supports (regfx picks what it needs)
    VkPhysicalDeviceDynamicRenderingFeatures dynamicRendering { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES };
    VkPhysicalDeviceFeatures2 features2 { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &dynamicRendering };
    d->f.vkGetPhysicalDeviceFeatures2(d->physicalDevice, &features2);

    VkDeviceCreateInfo dci { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.pNext = &features2;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = extensions;
    if (auto r = d->f.vkCreateDevice(d->physicalDevice, &dci, nullptr, &d->device);
        r != VK_SUCCESS) {
        throw AException("vkCreateDevice failed: {}"_format(int(r)));
    }
    d->f.vkGetDeviceQueue(d->device, d->family, 0, &d->queue);

    regfx::VkInitInfo init;
    init.proc = d->f.vkGetInstanceProcAddr;
    init.instance = d->instance;
    init.physical_device = d->physicalDevice;
    init.device = d->device;
    init.graphics_queue_family_index = d->family;
    init.graphics_queue = d->queue;
    init.enable_dynamic_rendering = dynamicRendering.dynamicRendering == VK_TRUE;
    init.enable_dual_source_blending = features2.features.dualSrcBlend == VK_TRUE;
    init.enable_independent_blend = features2.features.independentBlend == VK_TRUE;
    init.error_callback = { nullptr, [](void*, std::string_view s) { aui::logger().err(LOG_TAG) << AString::fromUtf8(s); } };
    regfxDevice = regfx::VKDevice::Create(std::move(init));
    if (!regfxDevice) {
        throw AException("regfx: unable to create a Vulkan device");
    }
    return d;
}

}   // namespace

struct RegfxVulkanPresenter::Impl {
    _<VulkanDevice> vk;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFence acquireFence = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D extent {};
    std::vector<VkImage> images;
    uint32_t acquired = UINT32_MAX;
    bool needsRebuild = true;
    bool vsync = true;
    regfx::VKDevice* regfxDevice = nullptr;   // owned by RegfxRuntime

    ~Impl() {
        if (!vk) return;
        vk->f.vkDeviceWaitIdle(vk->device);
        destroySwapchain();
        if (acquireFence) vk->f.vkDestroyFence(vk->device, acquireFence, nullptr);
        if (surface) vk->f.vkDestroySurfaceKHR(vk->instance, surface, nullptr);
    }

    void destroySwapchain() {
        if (swapchain) vk->f.vkDestroySwapchainKHR(vk->device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
        images.clear();
    }

    bool createSwapchain(glm::uvec2 size) {
        auto& f = vk->f;
        VkSurfaceCapabilitiesKHR caps;
        if (f.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk->physicalDevice, surface, &caps) != VK_SUCCESS) {
            return false;
        }
        if (caps.currentExtent.width != UINT32_MAX) {
            extent = caps.currentExtent;
        } else {
            extent = { std::clamp(size.x, caps.minImageExtent.width, caps.maxImageExtent.width),
                       std::clamp(size.y, caps.minImageExtent.height, caps.maxImageExtent.height) };
        }
        if (extent.width == 0 || extent.height == 0) {
            return false;
        }

        uint32_t count = 0;
        f.vkGetPhysicalDeviceSurfaceFormatsKHR(vk->physicalDevice, surface, &count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(count);
        f.vkGetPhysicalDeviceSurfaceFormatsKHR(vk->physicalDevice, surface, &count, formats.data());
        VkSurfaceFormatKHR chosen {};
        for (auto wanted : { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM }) {
            for (auto& s : formats) {
                if (s.format == wanted && s.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                    chosen = s;
                    break;
                }
            }
            if (chosen.format != VK_FORMAT_UNDEFINED) break;
        }
        if (chosen.format == VK_FORMAT_UNDEFINED) {
            if (formats.empty()) return false;
            chosen = formats[0];
        }
        format = chosen.format;

        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        if (!vsync) {
            uint32_t modeCount = 0;
            f.vkGetPhysicalDeviceSurfacePresentModesKHR(vk->physicalDevice, surface, &modeCount, nullptr);
            std::vector<VkPresentModeKHR> modes(modeCount);
            f.vkGetPhysicalDeviceSurfacePresentModesKHR(vk->physicalDevice, surface, &modeCount, modes.data());
            for (auto wanted : { VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR }) {
                if (std::find(modes.begin(), modes.end(), wanted) != modes.end()) {
                    mode = wanted;
                    break;
                }
            }
        }

        VkSwapchainCreateInfoKHR sci { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
        sci.surface = surface;
        sci.minImageCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && sci.minImageCount > caps.maxImageCount) sci.minImageCount = caps.maxImageCount;
        sci.imageFormat = chosen.format;
        sci.imageColorSpace = chosen.colorSpace;
        sci.imageExtent = extent;
        sci.imageArrayLayers = 1;
        sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.preTransform = caps.currentTransform;
        sci.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                                 ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                                 : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
        sci.presentMode = mode;
        sci.clipped = VK_TRUE;
        sci.oldSwapchain = swapchain;
        VkSwapchainKHR newSwapchain = VK_NULL_HANDLE;
        auto r = f.vkCreateSwapchainKHR(vk->device, &sci, nullptr, &newSwapchain);
        destroySwapchain();
        if (r != VK_SUCCESS) {
            return false;
        }
        swapchain = newSwapchain;
        f.vkGetSwapchainImagesKHR(vk->device, swapchain, &count, nullptr);
        images.resize(count);
        f.vkGetSwapchainImagesKHR(vk->device, swapchain, &count, images.data());
        needsRebuild = false;
        return true;
    }
};

RegfxVulkanPresenter::RegfxVulkanPresenter(_unique<Impl> impl, _<RegfxRuntime> runtime)
  : mImpl(std::move(impl)), mRuntime(std::move(runtime)) {}

RegfxVulkanPresenter::~RegfxVulkanPresenter() = default;

_unique<RegfxVulkanPresenter> RegfxVulkanPresenter::make(const RegfxVulkanSurfaceFactory& factory) {
    auto impl = std::make_unique<Impl>();
    _<RegfxRuntime> runtime = gRuntimeWeak.lock();
    _<VulkanDevice> vk = gDeviceWeak.lock();
    if (!runtime || !vk) {
        regfx::VKDevice* regfxDevice = nullptr;
        vk = createDevice(factory, regfxDevice);
        runtime = RegfxRuntime::make(std::unique_ptr<regfx::Device>(regfxDevice), vk);
        gRuntimeWeak = runtime;
        gDeviceWeak = vk;
    }
    impl->vk = vk;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the device is made by this backend
    impl->regfxDevice = static_cast<regfx::VKDevice*>(&runtime->device());
    impl->vsync = (ARenderingContextOptions::get().flags & ARenderContextFlags::NO_VSYNC) == ARenderContextFlags::DEFAULT;

    impl->surface = factory.createSurface(vk->instance, vk->f.vkGetInstanceProcAddr);
    if (!impl->surface) {
        throw AException("unable to create a Vulkan surface");
    }
    VkBool32 supported = VK_FALSE;
    vk->f.vkGetPhysicalDeviceSurfaceSupportKHR(vk->physicalDevice, vk->family, impl->surface, &supported);
    if (!supported) {
        throw AException("the Vulkan queue can't present to the window");
    }
    VkFenceCreateInfo fci { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    vk->f.vkCreateFence(vk->device, &fci, nullptr, &impl->acquireFence);
    auto vsync = impl->vsync;
    auto result = _unique<RegfxVulkanPresenter>(new RegfxVulkanPresenter(std::move(impl), std::move(runtime)));
    result->mVsync = vsync;
    return result;
}

regfx::Arc<regfx::Texture> RegfxVulkanPresenter::acquire(glm::uvec2 size) {
    auto& i = *mImpl;
    auto& f = i.vk->f;
    if (i.swapchain && (i.extent.width != size.x || i.extent.height != size.y)) {
        i.needsRebuild = true;
    }
    if (i.needsRebuild || !i.swapchain) {
        f.vkDeviceWaitIdle(i.vk->device);
        if (!i.createSwapchain(size)) {
            return nullptr;
        }
    }
    f.vkResetFences(i.vk->device, 1, &i.acquireFence);
    uint32_t index;
    auto r = f.vkAcquireNextImageKHR(i.vk->device, i.swapchain, UINT64_MAX, VK_NULL_HANDLE, i.acquireFence, &index);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        i.needsRebuild = true;
        return nullptr;
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
        return nullptr;
    }
    f.vkWaitForFences(i.vk->device, 1, &i.acquireFence, VK_TRUE, UINT64_MAX);
    i.acquired = index;
    return i.regfxDevice->wrapFramebuffer(i.images[index], i.format, { i.extent.width, i.extent.height });
}

void RegfxVulkanPresenter::present() {
    auto& i = *mImpl;
    if (i.acquired == UINT32_MAX) {
        return;
    }
    VkPresentInfoKHR info { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    info.swapchainCount = 1;
    info.pSwapchains = &i.swapchain;
    info.pImageIndices = &i.acquired;
    auto r = i.vk->f.vkQueuePresentKHR(i.vk->queue, &info);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
        i.needsRebuild = true;
    }
    i.acquired = UINT32_MAX;
}

void RegfxVulkanPresenter::setVsync(bool enabled) {
    if (mVsync == enabled) return;
    mVsync = enabled;
    mImpl->vsync = enabled;
    mImpl->needsRebuild = true;
}
