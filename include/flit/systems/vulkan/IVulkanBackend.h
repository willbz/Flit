//
// Created by willbz on 1/30/26.
//

#pragma once
#include <vulkan/vulkan.h>
#include <functional>

namespace Flit {

    struct IVulkanBackend {
        virtual ~IVulkanBackend() = default;

        virtual VkInstance GetInstance() const = 0;
        virtual VkPhysicalDevice GetPhysicalDevice() const = 0;
        virtual VkDevice GetDevice() const = 0;
        virtual VkQueue GetGraphicsQueue() const = 0;
        virtual uint32_t GetGraphicsQueueFamily() const = 0;
        virtual VkFormat GetSwapchainFormat() const = 0;

        virtual void ImmediateSubmit(std::function<void(VkCommandBuffer)>&& func) = 0;
    };

}