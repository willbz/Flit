//
// Created by willbz on 9/4/26.
//
#pragma once

#include <functional>
#include <vulkan/vulkan.h>

namespace Flit {

    using VulkanOverlayCallback =
        std::function<void(VkCommandBuffer commandBuffer)>;

    class IVulkanOverlayHost {
    public :
        virtual ~IVulkanOverlayHost() = default;

        virtual void SetOverlayCallback(
            VulkanOverlayCallback callback
        ) = 0;

        virtual void ClearOverlayCallback() = 0;
    };

}