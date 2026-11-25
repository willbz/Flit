#include "flit/systems/vulkan/vk_loader.h"

#include <iostream>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/type_ptr.hpp>

#include <fastgltf/glm_element_traits.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/core.hpp>
#include <fastgltf/types.hpp>

#include "flit/systems/vulkan/vk_types.h"

#include "flit/systems/vulkan/vk_renderer.h"
#include "flit/core/logging/Logger.h"

VkFilter extract_filter(fastgltf::Filter filter) {
    switch (filter) {
    case fastgltf::Filter::Nearest:
    case fastgltf::Filter::NearestMipMapNearest:
    case fastgltf::Filter::NearestMipMapLinear:
        return VK_FILTER_NEAREST;

    case fastgltf::Filter::Linear:
    case fastgltf::Filter::LinearMipMapNearest:
    case fastgltf::Filter::LinearMipMapLinear:
    default:
        return VK_FILTER_LINEAR;
    }
}

VkSamplerMipmapMode extract_mipmap_mode(fastgltf::Filter filter)
{
    switch (filter) {
    case fastgltf::Filter::NearestMipMapNearest:
    case fastgltf::Filter::LinearMipMapNearest:
        return VK_SAMPLER_MIPMAP_MODE_NEAREST;

    case fastgltf::Filter::NearestMipMapLinear:
    case fastgltf::Filter::LinearMipMapLinear:
    default:
        return VK_SAMPLER_MIPMAP_MODE_LINEAR;
    }
}

std::optional<AllocatedImage> load_image(VulkanRenderer* renderer, fastgltf::Asset& asset, fastgltf::Image& image) {
    AllocatedImage newImage{};

    int width, height, nrChannels;

    std::visit(
        fastgltf::visitor{
            [&](fastgltf::sources::ByteView& byteView) {
                unsigned char* data = stbi_load_from_memory(
                    reinterpret_cast<const stbi_uc*>(byteView.bytes.data()),
                    static_cast<int>(byteView.bytes.size()),
                    &width, &height, &nrChannels, 4);

                if (data) {
                    VkExtent3D imagesize;
                    imagesize.width = width;
                    imagesize.height = height;
                    imagesize.depth = 1;

                    newImage = renderer->create_image(data, imagesize,
                        VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_SAMPLED_BIT, true);

                    stbi_image_free(data);
                } else {
                  Flit::LogError(std::format(
                      "Failed to load image from ByteView: {}. Reason: {}",
                      image.name, stbi_failure_reason()));
                }
            },
            [&](fastgltf::sources::URI& filePath) {
                assert(filePath.fileByteOffset == 0);
                assert(filePath.uri.isLocalPath());

                const std::string path(filePath.uri.path().begin(), filePath.uri.path().end());

                unsigned char* data = stbi_load(path.c_str(), &width, &height, &nrChannels, 4);
                if (data) {
                    VkExtent3D imagesize;
                    imagesize.width = width;
                    imagesize.height = height;
                    imagesize.depth = 1;

                    newImage = renderer->create_image(data, imagesize, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, true);

                    stbi_image_free(data);
                } else {
                    Flit::LogError(std::format("Failed to load image from URI: {}. Reason: {}", path, stbi_failure_reason()));
                }
            },
            [&](fastgltf::sources::Vector& vector) {
                unsigned char* data = stbi_load_from_memory(reinterpret_cast<stbi_uc*>(vector.bytes.data()), static_cast<int>(vector.bytes.size()),
                    &width, &height, &nrChannels, 4);
                if (data) {
                    VkExtent3D imagesize;
                    imagesize.width = width;
                    imagesize.height = height;
                    imagesize.depth = 1;

                    newImage = renderer->create_image(data, imagesize, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, true);

                    stbi_image_free(data);
                } else {
                    Flit::LogError(std::format("Failed to load image from vector: {}. Reason: {}", image.name, stbi_failure_reason()));
                }
            },
            [&](fastgltf::sources::BufferView& view) {
                auto& bufferView = asset.bufferViews[view.bufferViewIndex];
                auto& buffer = asset.buffers[bufferView.bufferIndex];

                std::visit(fastgltf::visitor{
                    [&](fastgltf::sources::URI& filePath) {
                        const std::string path(filePath.uri.path().begin(), filePath.uri.path().end());
                        unsigned char* data = stbi_load(path.c_str(), &width, &height, &nrChannels, 4);
                        if (data) {
                            VkExtent3D imagesize;
                            imagesize.width = width;
                            imagesize.height = height;
                            imagesize.depth = 1;

                            newImage = renderer->create_image(data, imagesize, VK_FORMAT_R8G8B8A8_UNORM,
                                VK_IMAGE_USAGE_SAMPLED_BIT, true);

                            stbi_image_free(data);
                        }
                    },
                    [&](fastgltf::sources::Vector& vector) {
                        unsigned char* data = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(vector.bytes.data()) + bufferView.byteOffset, static_cast<int>(bufferView.byteLength), &width, &height, &nrChannels, 4);
                        if (data) {
                            VkExtent3D imagesize;
                            imagesize.width = width;
                            imagesize.height = height;
                            imagesize.depth = 1;

                            newImage = renderer->create_image(data, imagesize, VK_FORMAT_R8G8B8A8_UNORM,
                                VK_IMAGE_USAGE_SAMPLED_BIT, true);

                            stbi_image_free(data);
                        } else {
                            Flit::LogError(std::format("Failed to load image from buffer view: {}. Reason: {}", image.name, stbi_failure_reason()));
                        }
                    },
                    [&](fastgltf::sources::ByteView& byteView) {
                            unsigned char* data = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(byteView.bytes.data()) + bufferView.byteOffset, static_cast<int>(bufferView.byteLength), &width, &height, &nrChannels, 4);
                            if (data) {
                                VkExtent3D imagesize;
                                imagesize.width = width;
                                imagesize.height = height;
                                imagesize.depth = 1;

                                newImage = renderer->create_image(data, imagesize, VK_FORMAT_R8G8B8A8_UNORM,
                                    VK_IMAGE_USAGE_SAMPLED_BIT, true);

                                stbi_image_free(data);
                            }
                            else {
                                Flit::LogError(std::format("Failed to load image from buffer view: {}. Reason: {}", image.name, stbi_failure_reason()));
                            }
                    },
                    [&](fastgltf::sources::Array& array) {
                        unsigned char* data = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(array.bytes.data()) + bufferView.byteOffset, static_cast<int>(bufferView.byteLength), &width, &height, &nrChannels, 4);
                        if (data) {
                            VkExtent3D imagesize;
                            imagesize.width = width;
                            imagesize.height = height;
                            imagesize.depth = 1;

                            newImage = renderer->create_image(data, imagesize, VK_FORMAT_R8G8B8A8_UNORM,
                                VK_IMAGE_USAGE_SAMPLED_BIT, true);

                            stbi_image_free(data);
                        }
                        else {
                            Flit::LogError(std::format("Failed to load image from array: {}. Reason: {}", image.name, stbi_failure_reason()));
                        }
                    },
                    [&](auto&) {
                        Flit::LogError(std::format("Failed to load image '{}': Unsupported buffer data", image.name));
                    }
                }, buffer.data);
            },
            [](auto&) {},
        },
        image.data
    );

    if (newImage.image == VK_NULL_HANDLE) {
        return {};
    }
    return newImage;
}

std::optional<std::shared_ptr<LoadedGLTF>> loadGltf(VulkanRenderer* renderer, const std::filesystem::path& filePath) {

    Flit::LogTrace(std::format("Loading GLTF: {}", filePath.string()));

    std::filesystem::path resolved = filePath;
    if (resolved.is_relative()) {
        resolved = std::filesystem::absolute(resolved);
    }

    resolved = std::filesystem::weakly_canonical(resolved);

    Flit::LogTrace(std::format("Loading GLTF (resolved): {}", resolved.string()));

    if (!std::filesystem::exists(resolved)) {
        Flit::LogError(std::format("GLTF file does not exist: {}", resolved.string()));
        return {};
    }

    std::shared_ptr<LoadedGLTF> scene = std::make_shared<LoadedGLTF>();
    scene->creator = renderer;
    LoadedGLTF& file = *scene.get();

    fastgltf::Parser parser{};

    constexpr auto gltfOptions =
        fastgltf::Options::DontRequireValidAssetMember |
        fastgltf::Options::AllowDouble |
        fastgltf::Options::LoadExternalBuffers |
        fastgltf::Options::LoadExternalImages;

    auto data = fastgltf::GltfDataBuffer::FromPath(filePath);
    if (data.error() != fastgltf::Error::None) {
        Flit::LogError(std::format(
            "Failed to load glTF file: {}", filePath.string()
        ));
        return {};
    }

    fastgltf::Asset gltf;
    const std::filesystem::path baseDirectory = resolved.parent_path();

    if (const auto type = fastgltf::determineGltfFileType(data.get()); type == fastgltf::GltfType::glTF) {
        auto load = parser.loadGltfBinary(
            data.get(),
            baseDirectory,
            gltfOptions
        );

        if (!load) {
            Flit::LogError(std::format(
                "Failed to load glTF: {} \n",
                fastgltf::to_underlying(load.error())
            ));
            return {};
        }

        gltf = std::move(load.get());
    } else if (type == fastgltf::GltfType::GLB) {
        auto load = parser.loadGltfBinary(
            data.get(),
            baseDirectory,
            gltfOptions
        );

        if (!load) {
            Flit::LogError(std::format(
                "Failed to load GLB '{}': {} \n",
                resolved.string(),
                fastgltf::to_underlying(load.error())
            ));
            return {};
        }

        gltf = std::move(load.get());
    }
    else {
        Flit::LogError(std::format(
            "Could not determine glTF container type for '{}'",
            resolved.string()
        ));
        return {};
    }

    std::vector<DescriptorAllocatorGrowable::PoolSizeRatio> sizes = {
        { .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .ratio = 3 },
        { .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .ratio = 3 },
        { .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .ratio = 1 }
    };

    // Reserve one extra slot for the default material
    const std::size_t materialSlotCount = gltf.materials.size() + 1;

    file.descriptorPool.init(
        renderer->_device,
        static_cast<uint32_t>(materialSlotCount),
        sizes
    );

    for (fastgltf::Sampler& sampler : gltf.samplers) {

        VkSamplerCreateInfo sampl = { .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .pNext = nullptr };
        sampl.maxLod = VK_LOD_CLAMP_NONE;
        sampl.minLod = 0;

        sampl.magFilter = extract_filter(sampler.magFilter.value_or(fastgltf::Filter::Nearest));
        sampl.minFilter = extract_filter(sampler.minFilter.value_or(fastgltf::Filter::Nearest));

        sampl.mipmapMode = extract_mipmap_mode(sampler.minFilter.value_or(fastgltf::Filter::Nearest));

        VkSampler newSampler;
        vkCreateSampler(renderer->_device, &sampl, nullptr, &newSampler);

        file.samplers.push_back(newSampler);
    }

    std::vector<std::shared_ptr<MeshAsset>> meshes;
    std::vector<std::shared_ptr<Node>> nodes;
    std::vector<AllocatedImage> images;
    std::vector<std::shared_ptr<GLTFMaterial>> materials;

    for (fastgltf::Image& image : gltf.images) {
		std::optional<AllocatedImage> img = load_image(renderer, gltf, image);

        if (img.has_value()) {
            images.push_back(*img);
			file.images[image.name.c_str()] = *img;
        } else {
			// If the image failed to load, we need a default texture to fill in.
            images.push_back(renderer->_errorCheckerboardImage);
            Flit::LogError(std::format("Failed to load image: {}", image.name));
		}
    }

    file.materialDataBuffer = renderer->create_buffer(
        sizeof(GLTFMetallic_Roughness::MaterialConstants) * materialSlotCount,
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        VMA_MEMORY_USAGE_CPU_TO_GPU
    );

    int data_index = 0;
    auto* sceneMaterialConstants =
        static_cast<GLTFMetallic_Roughness::MaterialConstants *>(
            file.materialDataBuffer.info.pMappedData
        );

    for (fastgltf::Material& mat : gltf.materials) {
        auto newMat = std::make_shared<GLTFMaterial>();
        materials.push_back(newMat);
        file.materials[mat.name.c_str()] = newMat;

        GLTFMetallic_Roughness::MaterialConstants constants{};
        constants.colorFactors.x = mat.pbrData.baseColorFactor[0];
        constants.colorFactors.y = mat.pbrData.baseColorFactor[1];
        constants.colorFactors.z = mat.pbrData.baseColorFactor[2];
        constants.colorFactors.w = mat.pbrData.baseColorFactor[3];

        constants.metal_rough_factors.x = mat.pbrData.metallicFactor;
        constants.metal_rough_factors.y = mat.pbrData.roughnessFactor;
        sceneMaterialConstants[data_index] = constants;

        auto passType = MaterialPass::MainColor;
        if (mat.alphaMode == fastgltf::AlphaMode::Blend) {
            passType = MaterialPass::Transparent;
        }

        GLTFMetallic_Roughness::MaterialResources materialResources{};
        materialResources.colorImage = renderer->_whiteImage;
        materialResources.colorSampler = renderer->_defaultSamplerLinear;
        materialResources.metalRoughImage = renderer->_whiteImage;
        materialResources.metalRoughSampler = renderer->_defaultSamplerLinear;

        materialResources.dataBuffer = file.materialDataBuffer.buffer;
        materialResources.dataBufferOffset = data_index * sizeof(GLTFMetallic_Roughness::MaterialConstants);

        if (mat.pbrData.baseColorTexture.has_value()) {
            materialResources.colorImage = renderer->_errorCheckerboardImage;

            const std::size_t textureIndex =
                mat.pbrData.baseColorTexture->textureIndex;

            if (textureIndex >= gltf.textures.size()) {
                Flit::LogError(std::format(
                    "Material '{}' references invalid base-color texture index {}",
                    mat.name,
                    textureIndex
                ));
            } else {
                const auto& texture = gltf.textures[textureIndex];

                if (!texture.imageIndex.has_value()) {
                    Flit::LogError(std::format(
                        "Base-color texture {} on material '{}' has no image",
                        textureIndex,
                        mat.name
                    ));
                } else if (*texture.imageIndex >= images.size()) {
                    Flit::LogError(std::format(
                        "Material '{}' references invalid image index {}",
                        mat.name,
                        *texture.imageIndex
                    ));
                } else {
                    materialResources.colorImage =
                        images[*texture.imageIndex];
                }

                if (texture.samplerIndex.has_value()) {
                    if (*texture.samplerIndex < file.samplers.size()) {
                        materialResources.colorSampler =
                            file.samplers[*texture.samplerIndex];
                    } else {
                        Flit::LogError(std::format(
                            "Material '{}' references invalid sampler index {}",
                            mat.name,
                            *texture.samplerIndex
                        ));
                    }
                }
            }
        }

        newMat->data = renderer->metalRoughMaterial.write_material(
            renderer->_device,
            passType,
            materialResources,
            file.descriptorPool
        );

        data_index++;
    }

    auto defaultMaterial = std::make_shared<GLTFMaterial>();

    GLTFMetallic_Roughness::MaterialConstants constants{};
    constants.colorFactors = glm::vec4(1.0f);
    constants.metal_rough_factors = glm::vec4(
        0.0f, // Metallic,
        1.0f, // Roughness
        0.0f,
        0.0f
    );
    sceneMaterialConstants[0] = constants;

    GLTFMetallic_Roughness::MaterialResources resources{};
    resources.colorImage = renderer->_whiteImage;
    resources.colorSampler = renderer->_defaultSamplerLinear;
    resources.metalRoughImage = renderer->_whiteImage;
    resources.metalRoughSampler = renderer->_defaultSamplerLinear;
    resources.dataBuffer = file.materialDataBuffer.buffer;
    resources.dataBufferOffset = 0;

    defaultMaterial->data = renderer->metalRoughMaterial.write_material(
        renderer->_device,
        MaterialPass::MainColor,
        resources,
        file.descriptorPool
    );

    materials.push_back(defaultMaterial);
    file.materials["__default"] = defaultMaterial;

    std::vector<uint32_t> indices;
    std::vector<Flit::Vertex> vertices;

    for (fastgltf::Mesh& mesh : gltf.meshes) {
        auto newmesh = std::make_shared<MeshAsset>();
        meshes.push_back(newmesh);
        file.meshes[mesh.name.c_str()] = newmesh;
        newmesh->name = mesh.name;

        indices.clear();
        vertices.clear();

        for (auto&& p : mesh.primitives) {
            GeoSurface newSurface;
            newSurface.startIndex = static_cast<uint32_t>(indices.size());
            newSurface.count = static_cast<uint32_t>(gltf.accessors[p.indicesAccessor.value()].count);

            size_t initial_vtx = vertices.size();

            {
                fastgltf::Accessor& indexaccessor = gltf.accessors[p.indicesAccessor.value()];
                indices.reserve(indices.size() + indexaccessor.count);

                fastgltf::iterateAccessor<std::uint32_t>(gltf, indexaccessor,
                    [&](const std::uint32_t idx) {
                        indices.push_back(idx + initial_vtx);
                    });
            }

            {
                fastgltf::Accessor& posAccessor = gltf.accessors.at(p.findAttribute("POSITION")->accessorIndex);
                vertices.resize(vertices.size() + posAccessor.count);

                fastgltf::iterateAccessorWithIndex<glm::vec3>(gltf, posAccessor,
                    [&](const glm::vec3 v, const size_t index) {
                        Flit::Vertex newvtx{};
                        newvtx.position = v;
                        newvtx.normal = { 1, 0, 0 };
                        newvtx.color = glm::vec4{ 1.f };
                        newvtx.uv_x = 0;
                        newvtx.uv_y = 0;
                        vertices[initial_vtx + index] = newvtx;
                    });
            }

            if (auto normals = p.findAttribute("NORMAL"); normals != p.attributes.end()) {
                fastgltf::iterateAccessorWithIndex<glm::vec3>(gltf, gltf.accessors.at(normals->accessorIndex),
                    [&](const glm::vec3 v, const size_t index) {
                        vertices[initial_vtx + index].normal = v;
                    });
            }

            if (auto uv = p.findAttribute("TEXCOORD_0"); uv != p.attributes.end()) {
                fastgltf::iterateAccessorWithIndex<glm::vec2>(gltf, gltf.accessors.at(uv->accessorIndex),
                    [&](glm::vec2 v, size_t index) {
                        vertices[initial_vtx + index].uv_x = v.x;
                        vertices[initial_vtx + index].uv_y = v.y;
                    });
            }

            if (auto colors = p.findAttribute("COLOR_0"); colors != p.attributes.end()) {
                fastgltf::iterateAccessorWithIndex<glm::vec4>(gltf, gltf.accessors.at(colors->accessorIndex),
                    [&](const glm::vec4 v, const size_t index) {
                        vertices[initial_vtx + index].color = v;
                    });
            }

            if (p.materialIndex.has_value() &&
                *p.materialIndex < materials.size()) {
                newSurface.material = materials[*p.materialIndex];
            }
            else {
                newSurface.material = defaultMaterial;
            }

			glm::vec3 minpos = vertices[initial_vtx].position;
			glm::vec3 maxpos = vertices[initial_vtx].position;
            for (size_t i = initial_vtx; i < vertices.size(); i++) {
				minpos = glm::min(minpos, vertices[i].position);
				maxpos = glm::max(maxpos, vertices[i].position);
            }

            newSurface.bounds.origin = (maxpos + minpos) / 2.f;
            newSurface.bounds.extents = (maxpos - minpos) / 2.f;
			newSurface.bounds.sphereRadius = glm::length(newSurface.bounds.extents);

            newmesh->surfaces.push_back(newSurface);
        }

        newmesh->meshBuffers = renderer->uploadMesh(indices, vertices);
    }

    for (fastgltf::Node& node : gltf.nodes) {
        std::shared_ptr<Node> newNode;

        if (node.meshIndex.has_value()) {
            newNode = std::make_shared<MeshNode>();
            dynamic_cast<MeshNode*>(newNode.get())->mesh = meshes[*node.meshIndex];
        }
        else {
            newNode = std::make_shared<Node>();
        }

        nodes.push_back(newNode);
        file.nodes[node.name.c_str()] = newNode;

        newNode->localTransform = glm::make_mat4(fastgltf::getTransformMatrix(node).data());
    }

    for (size_t i = 0; i < gltf.nodes.size(); i++) {
        fastgltf::Node& node = gltf.nodes[i];
        std::shared_ptr<Node>& sceneNode = nodes[i];

        for (auto& c : node.children) {
            sceneNode->children.push_back(nodes[c]);
            nodes[c]->parent = sceneNode;
        }
    }

    for (auto& node : nodes) {
        if (node->parent.lock() == nullptr) {
            file.topNodes.push_back(node);
            node->refreshTransform(glm::mat4{ 1.f });
        }
    }
    return scene;
}

void LoadedGLTF::Draw(const glm::mat4& topMatrix, DrawContext& ctx) {
    for (auto& n : topNodes) {
        n->Draw(topMatrix, ctx);
    }
}

void LoadedGLTF::clearAll() {
	VkDevice dv = creator->_device;

    descriptorPool.destroy_pools(dv);
	creator->destroy_buffer(materialDataBuffer);

    for (auto& [k, v] : meshes) {
		creator->destroy_buffer(v->meshBuffers.indexBuffer);
		creator->destroy_buffer(v->meshBuffers.vertexBuffer);
    }

    for (auto& [k, v] : images) {
        if (v.image == creator->_errorCheckerboardImage.image) {
			continue; // don't destroy the default images
        }
        creator->destroy_image(v);
	}

    for (auto& sampler : samplers) {
        vkDestroySampler(dv, sampler, nullptr);
	}
}