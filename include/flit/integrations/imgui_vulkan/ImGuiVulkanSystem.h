//
// Created by willbz on 1/30/26.
//

#pragma once
#include <memory>

#include "IImGuiService.h"
#include "flit/core/event/IEventBus.h"
#include "flit/systems/sdl/ISDLWindowService.h"
#include "flit/core/system/System.h"
#include "flit/systems/vulkan/IVulkanBackend.h"
#include "flit/systems/vulkan/IVulkanOverlayHost.h"

std::unique_ptr<Flit::System> CreateImGuiVulkanModule();

class ImGuiVulkanSystem : public Flit::System, public Flit::IImGuiService {
public:
    [[nodiscard]] std::string_view Name() const override { return "ImGui"; }

    void Init(Flit::ServiceRegistry& services) override;
    void Shutdown(Flit::ServiceRegistry& services) override;

    void PreUpdate(const Flit::FrameContext &ctx) override;

    void Submit(std::function<void()>&& uiFunc) override;

private:
    void RenderOverlay(VkCommandBuffer commandBuffer);

    Flit::IVulkanBackend* backend_ = nullptr;
    Flit::IVulkanOverlayHost* overlayHost_ = nullptr;
    Flit::ISDLWindowService* windowService_ = nullptr;

    VkDescriptorPool imguiPool_ = VK_NULL_HANDLE;
    std::vector<std::function<void()>> frameCallbacks_;
};
