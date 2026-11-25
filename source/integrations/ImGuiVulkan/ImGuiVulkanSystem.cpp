//
// Created by willbz on 1/30/26.
//

#include "flit/integrations/imgui_vulkan/ImGuiVulkanSystem.h"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include "flit/core/logging/Logger.h"
#include "flit/systems/sdl/SDLInputEvent.h"

std::unique_ptr<Flit::System> CreateImGuiVulkanModule() {
    return std::make_unique<ImGuiVulkanSystem>();
}

void ImGuiVulkanSystem::Init(Flit::ServiceRegistry& services) {
    windowService_ = &services.Require<Flit::ISDLWindowService>();
    backend_ = &services.Require<Flit::IVulkanBackend>();
    overlayHost_ = &services.Require<Flit::IVulkanOverlayHost>();

    VkDescriptorPoolSize pool_sizes[] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 } };
    VkDescriptorPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = 1000;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes = pool_sizes;
    vkCreateDescriptorPool(backend_->GetDevice(), &pool_info, nullptr, &imguiPool_);

    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    ImGui_ImplSDL3_InitForVulkan(windowService_->GetRawWindow());

    VkFormat format = backend_->GetSwapchainFormat();

    ImGui_ImplVulkan_InitInfo init_info = {};
    init_info.Instance = backend_->GetInstance();
    init_info.PhysicalDevice = backend_->GetPhysicalDevice();
    init_info.Device = backend_->GetDevice();
    init_info.Queue = backend_->GetGraphicsQueue();
    init_info.DescriptorPool = imguiPool_;
    init_info.MinImageCount = 3;
    init_info.ImageCount = 3;
    init_info.UseDynamicRendering = true;
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &format,
    };

    init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

    ImGui_ImplVulkan_Init(&init_info);

    // TODO: Figure out if this is important as modern ImGui no longer has this
    // backend_->ImmediateSubmit([](VkCommandBuffer cmd) {
    //     ImGui_ImplVulkan_CreateFontsTexture();
    // });

    overlayHost_->SetOverlayCallback(
        [this](const VkCommandBuffer commandBuffer) {
            RenderOverlay(commandBuffer);
        }
    );

    services.Register<IImGuiService>(this);

    if (auto* bus = services.Get<Flit::IEventBus>()) {
        bus->Subscribe<Flit::SDLInputEvent>([](const Flit::SDLInputEvent& e) {
            ImGui_ImplSDL3_ProcessEvent(&e.event);
        });
    }

    Flit::LogInfo("ImGuiModule initialized!");
}

void ImGuiVulkanSystem::Shutdown(Flit::ServiceRegistry& services) {
    services.Unregister<IImGuiService>();

    if (overlayHost_) {
        overlayHost_->ClearOverlayCallback();
    }

    if (backend_) {
        vkDeviceWaitIdle(backend_->GetDevice());
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        vkDestroyDescriptorPool(backend_->GetDevice(), imguiPool_, nullptr);
    }

    frameCallbacks_.clear();
    overlayHost_ = nullptr;
    backend_ = nullptr;
    windowService_ = nullptr;
    imguiPool_ = VK_NULL_HANDLE;
}

void ImGuiVulkanSystem::PreUpdate(const Flit::FrameContext &ctx) {
    (void)ctx;

    if (!ImGui::GetCurrentContext()) {
        return;
    }

    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiVulkanSystem::RenderOverlay(const VkCommandBuffer commandBuffer) {
    if (!ImGui::GetCurrentContext()) {
        return;
    }

    for (const auto& func : frameCallbacks_) {
        func();
    }

    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(
        ImGui::GetDrawData(),
        commandBuffer
    );

    frameCallbacks_.clear();
}

void ImGuiVulkanSystem::Submit(std::function<void()>&& uiFunc) {
    frameCallbacks_.push_back(std::move(uiFunc));
}
