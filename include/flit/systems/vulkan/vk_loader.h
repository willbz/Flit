#pragma once

#include <unordered_map>
#include <filesystem>

#include "vk_types.h"
#include "flit/systems/vulkan/vk_descriptors.h"

class VulkanRenderer;

struct GLTFMaterial {
	MaterialInstance data;
};

struct Bounds {
    glm::vec3 origin;
	float sphereRadius;
    glm::vec3 extents;
};

struct GeoSurface {
	uint32_t startIndex;
	uint32_t count;
    Bounds bounds;
	std::shared_ptr<GLTFMaterial> material;
};

struct MeshAsset {
    std::string name;

    std::vector<GeoSurface> surfaces;
    GPUMeshBuffers meshBuffers{};
};

struct LoadedGLTF : IRenderable {

    std::unordered_map<std::string, std::shared_ptr<MeshAsset>> meshes;
    std::unordered_map<std::string, std::shared_ptr<Node>> nodes;
    std::unordered_map<std::string, AllocatedImage> images;
    std::unordered_map<std::string, std::shared_ptr<GLTFMaterial>> materials;

    std::vector<std::shared_ptr<Node>> topNodes;

    std::vector<VkSampler> samplers;

    DescriptorAllocatorGrowable descriptorPool;

    AllocatedBuffer materialDataBuffer{};

    VulkanRenderer* creator = nullptr;

    ~LoadedGLTF() { clearAll(); };

    virtual void Draw(const glm::mat4& topMatrix, DrawContext& ctx);

private:

    void clearAll();
};

std::optional<std::shared_ptr<LoadedGLTF>> loadGltf(VulkanRenderer* renderer, const std::filesystem::path& filePath);