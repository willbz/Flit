#pragma once

#include <memory>
#include <vector>
#include <functional>
#include <format>

#include <vulkan/vulkan.h>
// ReSharper disable once CppUnusedIncludeDirective
#include <vulkan/vk_enum_string_helper.h>
// ReSharper disable once CppUnusedIncludeDirective
#include <flit/core/logging/Logger.h>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include "vk_mem_alloc.h"
#include "flit/core/rendering/RenderTypes.h"

struct AllocatedImage {
    VkImage image;
    VkImageView imageView;
    VmaAllocation allocation;
    VkExtent3D imageExtent;
    VkFormat imageFormat;
};

struct AllocatedBuffer {
    VkBuffer buffer;
    VmaAllocation allocation;
    VmaAllocationInfo info;
};

struct GPUGLTFMaterial {
    glm::vec4 colorFactors;
    glm::vec4 metal_rough_factors;
    glm::vec4 extra[14];
};

static_assert(sizeof(GPUGLTFMaterial) == 256);

struct GPUSceneData {
    glm::mat4 view;
    glm::mat4 proj;
    glm::mat4 viewproj;
    glm::vec4 ambientColor;
    glm::vec4 sunlightDirection;
    glm::vec4 sunlightColor;
};

enum class MaterialPass :uint8_t {
    MainColor,
    Transparent,
    Other
};
struct MaterialPipeline {
    VkPipeline pipeline;
    VkPipelineLayout layout;
};

struct MaterialInstance {
    MaterialPipeline* pipeline;
    VkDescriptorSet materialSet;
    MaterialPass passType;
};

struct GPUMeshBuffers {
    AllocatedBuffer indexBuffer;
    AllocatedBuffer vertexBuffer;
    VkDeviceAddress vertexBufferAddress;
};

struct GPUDrawPushConstants {
    glm::mat4 worldMatrix;
    VkDeviceAddress vertexBuffer;
};

struct DrawContext;

// base class for renderable dynamic objects
class IRenderable {
public:
    virtual ~IRenderable() = default;

    virtual void Draw(const glm::mat4& topMatrix, DrawContext& ctx) = 0;
};

struct Node : IRenderable {

    // parent pointer must be a weak pointer to avoid circular dependencies
    std::weak_ptr<Node> parent;
    std::vector<std::shared_ptr<Node>> children;

    glm::mat4 localTransform;
    glm::mat4 worldTransform;

    void refreshTransform(const glm::mat4& parentMatrix)
    {
        worldTransform = parentMatrix * localTransform;
        for (const auto& c : children) {
            c->refreshTransform(worldTransform);
        }
    }

    void Draw(const glm::mat4& topMatrix, DrawContext& ctx) override {
        for (const auto& c : children) {
            c->Draw(topMatrix, ctx);
        }
    }
};

#define VK_CHECK(x)                                                       \
    do {                                                                  \
        VkResult err = (x);                                               \
        if (err != VK_SUCCESS) {                                          \
            Flit::LogError(std::format(                                   \
                "Vulkan error in function {} at {}:{}  Expression: {}  Error code: {}", \
                __func__, __FILE__, __LINE__, #x, string_VkResult(err))); \
            std::abort();                                                 \
        }                                                                 \
    } while (0)
