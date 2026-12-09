#include "flit/systems/vulkan/vk_renderer.h"

#include "VkBootstrap.h"

#define VMA_IMPLEMENTATION
#include "vk_mem_alloc.h"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/transform.hpp>

#include <SDL3/SDL_vulkan.h>

#include "flit/core/system/Runtime.h"
#include "flit/core/logging/Logger.h"

#include <chrono>
#include <ranges>
#include <thread>

#include "vk_images.h"
#include "vk_initializers.h"
#include "vk_pipelines.h"
#include "vk_builtin_shaders.h"
#include "flit/systems/vulkan/vk_types.h"
#include "flit/core/event/IEventBus.h"
#include "flit/core/event/WindowEvent.h"
#include "flit/systems/sdl/ISDLWindowService.h"

static std::unique_ptr<VulkanRenderer> g_renderer;

VulkanRenderer& VulkanRenderer::Get() {
	if (!g_renderer) {
		Flit::LogCritical("VulkanRenderer::Get() called before initialization.");
		std::abort();
	}
	return *g_renderer;
}

namespace {

	VkShaderModule CreateShaderModule(
		VkDevice device,
		std::span<const std::uint32_t> spirv
	) {
			if (spirv.empty()) {
				throw std::invalid_argument("Shader SPIR-V must not be empty");
			}

			VkShaderModuleCreateInfo createInfo{};
			createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
			createInfo.codeSize = spirv.size_bytes();
			createInfo.pCode = spirv.data();

			VkShaderModule module = VK_NULL_HANDLE;
			const VkResult result = vkCreateShaderModule(
				device,
				&createInfo,
				nullptr,
				&module
			);

			if (result != VK_SUCCESS) {
				throw std::runtime_error(std::format(
					"Failed to create shader module: VkResult {}",
					static_cast<int>(result)
				));
			}

			return module;
		}

	struct VulkanModule : Flit::System {
		[[nodiscard]] std::string_view Name() const override { return "VulkanSystem"; }

		void Init(Flit::ServiceRegistry& services) override {
			if (g_renderer) {
				Flit::LogCritical("Vulkan already initialized!");
				std::abort();
			}

			g_renderer = std::make_unique<VulkanRenderer>();
			g_renderer->init(services);

			services.Register<Flit::IVulkanBackend>(g_renderer.get());
			services.Register<Flit::IRenderer>(g_renderer.get());
			services.Register<Flit::IVulkanOverlayHost>(g_renderer.get());

			Flit::LogInfo("Vulkan initialized!");
		}

		void Shutdown(Flit::ServiceRegistry& services) override {
			services.Unregister<Flit::IRenderer>();
			services.Unregister<Flit::IVulkanBackend>();
			services.Unregister<Flit::IVulkanOverlayHost>();

			if (g_renderer) {
				g_renderer->cleanup();
				g_renderer.reset();
			}

			Flit::LogInfo("Vulkan shut down");
		}

		void PostUpdate(const Flit::FrameContext &ctx) override {
			(void)ctx;
			VulkanRenderer::Get().Step();
		}
	};

	VkPrimitiveTopology ToVkPrimitiveTopology(const Flit::PrimitiveTopology topology) {
		switch (topology) {
			case Flit::PrimitiveTopology::TriangleList:
				return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			case Flit::PrimitiveTopology::LineList:
				return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
			case Flit::PrimitiveTopology::LineStrip:
				return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
		}

		return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	}

	VkFormat ToVkVertexFormat(const Flit::VertexAttributeFormat format) {
		switch (format) {
			case Flit::VertexAttributeFormat::Float1:
				return VK_FORMAT_R32_SFLOAT;
			case Flit::VertexAttributeFormat::Float2:
				return VK_FORMAT_R32G32_SFLOAT;
			case Flit::VertexAttributeFormat::Float3:
				return VK_FORMAT_R32G32B32_SFLOAT;
			case Flit::VertexAttributeFormat::Float4:
				return VK_FORMAT_R32G32B32A32_SFLOAT;
		}

		return VK_FORMAT_R32G32B32_SFLOAT;
	}

	struct alignas(16) TexturedPushConstants {
		glm::mat4 clipFromLocal{1.0f};
		glm::vec4 tint{1.0f};
		glm::vec4 uvTransform{0.0f, 0.0f, 1.0f, 1.0f};
		VkDeviceAddress vertexBuffer = 0;
	};

}

namespace Flit::Vulkan {
	std::unique_ptr<System> CreateSystem() {
		return std::make_unique<VulkanModule>();
	}
}

static bool is_visible(const RenderObject& obj, const glm::mat4& viewProj) {
	constexpr std::array corners{
		glm::vec3 { 1, 1, 1 },
		glm::vec3 { 1, 1, -1 },
		glm::vec3 { 1, -1, 1 },
		glm::vec3 { 1, -1, -1 },
		glm::vec3 { -1, 1, 1 },
		glm::vec3 { -1, 1, -1 },
		glm::vec3 { -1, -1, 1 },
		glm::vec3 { -1, -1, -1 },
	};

	const glm::mat4 matrix = viewProj * obj.transform;

	glm::vec3 min = { 1.5, 1.5, 1.5 };
	glm::vec3 max = { -1.5, -1.5, -1.5 };

	for (int c = 0; c < 8; c++) {
		glm::vec4 v = matrix * glm::vec4(obj.bounds.origin + corners[c] * obj.bounds.extents, 1.f);

		v.x = v.x / v.w;
		v.y = v.y / v.w;
		v.z = v.z / v.w;

		// TODO: AABBs extending or crossing the camera cannot be safely rejected.
		if (v.w <= 0.0f) {
			return true;
		}

		min = glm::min(glm::vec3{ v.x, v.y, v.z }, min);
		max = glm::max(glm::vec3{ v.x, v.y, v.z }, max);
	}

	if (min.z > 1.f || max.z < 0.f || min.x > 1.f || max.x < -1.f || min.y > 1.f || max.y < -1.f) {
		return false;
	}
	return true;
}

Flit::MeshHandle VulkanRenderer::CreateMesh(const Flit::MeshDesc& desc) {
	auto mesh = std::make_shared<MeshAsset>();
	mesh->name = std::format("mesh_{}", meshResources_.size());
	mesh->meshBuffers = uploadMesh(desc.indices, desc.vertices);

	GeoSurface surface{};
	surface.startIndex = 0;
	surface.count = static_cast<uint32_t>(desc.indices.size());

	if (!desc.vertices.empty()) {
		glm::vec3 minPos = desc.vertices.front().position;
		glm::vec3 maxPos = desc.vertices.front().position;

		for (const auto& v : desc.vertices) {
			minPos = glm::min(minPos, v.position);
			maxPos = glm::max(maxPos, v.position);
		}

		surface.bounds.origin = (maxPos + minPos) * 0.5f;
		surface.bounds.extents = (maxPos - minPos) * 0.5f;
		surface.bounds.sphereRadius = glm::length(surface.bounds.extents);
	} else {
		surface.bounds.origin = glm::vec3(0.0f);
		surface.bounds.extents = glm::vec3(0.0f);
		surface.bounds.sphereRadius = 0.0f;
	}

	surface.material = std::make_shared<GLTFMaterial>();
	surface.material->data = defaultData;
	mesh->surfaces.push_back(surface);

	meshResources_.emplace_back(MeshResource{ .mesh = std::move(mesh) });
	return Flit::MeshHandle{ .id = static_cast<uint32_t>(meshResources_.size()) };
}

void VulkanRenderer::DestroyMesh(const Flit::MeshHandle handle) {
	MeshResource* meshResource = FindMesh(handle);
	if (!meshResource) {
		return;
	}

	destroy_buffer(meshResource->mesh->meshBuffers.indexBuffer);
	destroy_buffer(meshResource->mesh->meshBuffers.vertexBuffer);
	meshResources_[handle.id - 1].reset();
}

Flit::ModelHandle VulkanRenderer::LoadModel(const std::filesystem::path& path) {
	const std::filesystem::path resolvedPath =
		std::filesystem::weakly_canonical(std::filesystem::absolute(path));

	const auto loaded = loadGltf(this, resolvedPath);
	if (!loaded.has_value() || !loaded.value()) {
		throw std::runtime_error(std::format(
			"Failed to load glTF model '{}'",
			resolvedPath.string()
		));
	}

	modelResources_.emplace_back(ModelResource{
		.model = loaded.value(),
		.sourcePath = resolvedPath
	});

	return Flit::ModelHandle{
		.id = static_cast<uint32_t>(modelResources_.size())
	};
}

void VulkanRenderer::DestroyModel(const Flit::ModelHandle handle) {
	ModelResource* resource = FindModel(handle);
	if (!resource) {
		return;
	}

	modelResources_[handle.id - 1].reset();
}

void VulkanRenderer::SubmitModel(const Flit::ModelRenderItem& item) {
	if (!item.model.IsValid()) {
		return;
	}

	submittedModels_.push_back(item);
}

Flit::BufferHandle VulkanRenderer::CreateBuffer(
	const Flit::BufferBindingType type,
	const std::size_t size,
	const void* data
) {
	VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;

	switch (type) {
		case Flit::BufferBindingType::Vertex:
			usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
			break;
		case Flit::BufferBindingType::Storage:
			usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
			break;
		case Flit::BufferBindingType::Uniform:
			usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
			break;
	}

	BufferResource resource{};
	resource.buffer = create_buffer(size, usage, VMA_MEMORY_USAGE_CPU_TO_GPU);
	resource.type = type;
	resource.size = size;

	if (data != nullptr && size > 0) {
		std::memcpy(resource.buffer.info.pMappedData, data, size);
	}

	bufferResources_.emplace_back(resource);
	return Flit::BufferHandle{ .id = static_cast<uint32_t>(bufferResources_.size()) };
}

void VulkanRenderer::UpdateBuffer(
	Flit::BufferHandle handle,
	const void *data,
	std::size_t size,
	std::size_t offset
) {
	BufferResource* resource = FindBuffer(handle);
	if (!resource) {
		throw std::runtime_error("UpdateBuffer called with invalid BufferHandle");
	}

	if (offset + size > resource->size) {
		throw std::runtime_error(std::format(
		"UpdateBuffer out of range: offset {} + size {} exceeds buffer size {}",
			offset, size, resource->size
		));
	}

	std::memcpy(static_cast<std::byte*>(resource->buffer.info.pMappedData) + offset, data, size);
}

void VulkanRenderer::DestroyBuffer(const Flit::BufferHandle handle) {
	BufferResource* resource = FindBuffer(handle);
	if (!resource) {
		return;
	}

	destroy_buffer(resource->buffer);
	bufferResources_[handle.id - 1].reset();
}

void VulkanRenderer::SetView(const Flit::RenderView& view) {
	activeView_ = view;

	sceneData.view = view.view;
	sceneData.proj = view.proj;
	sceneData.viewproj = view.proj * view.view;
	sceneData.ambientColor = view.ambientColor;
	sceneData.sunlightDirection = view.sunlightDirection;
	sceneData.sunlightColor = view.sunlightColor;
}

void VulkanRenderer::SubmitOpaque(const Flit::RenderItem& item) {
	submittedOpaque_.push_back(item);
}

void VulkanRenderer::SubmitTransparent(const Flit::RenderItem& item) {
	submittedTransparent_.push_back(item);
}

Flit::TextureHandle VulkanRenderer::CreateTexture(const Flit::TextureDesc& desc) {
	if (desc.width == 0 || desc.height == 0) {
		throw std::runtime_error("CreateTexture requires non-zero width and height");
	}

	if (desc.format != Flit::TextureFormat::RGBA8_UNorm) {
		throw std::runtime_error("CreateTexture only supports RGBA8_UNorm textures");
	}

	const std::size_t expectedSize = static_cast<std::size_t>(desc.width) * static_cast<std::size_t>(desc.height) * 4;
	if (desc.data == nullptr || desc.size < expectedSize) {
		throw std::runtime_error("CreateTexture received invalid or undersized texture data");
	}

	TextureResource resource{};
	resource.width = desc.width;
	resource.height = desc.height;
	resource.format = desc.format;

	resource.image = create_image(
		const_cast<void*>(desc.data),
		VkExtent3D{ desc.width, desc.height, 1 },
		VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_USAGE_SAMPLED_BIT,
		false
	);

	resource.sampler = _defaultSamplerLinear;

	textureResources_.emplace_back(resource);
	return Flit::TextureHandle{ .id = static_cast<uint32_t>(textureResources_.size()) };
}

void VulkanRenderer::DestroyTexture(const Flit::TextureHandle handle) {
	TextureResource* resource = FindTexture(handle);
	 if (!resource) {
		 return;
	 }

	 destroy_image(resource->image);
	 textureResources_[handle.id - 1].reset();
}

Flit::MaterialHandle VulkanRenderer::CreateMaterial(const Flit::MaterialDesc& desc) {
	if (desc.depthWrite && !desc.depthTest) {
		throw std::invalid_argument(
			"Material depthWrite requires depthTest"
		);
	}

	if (desc.baseColor.texture.IsValid() && !FindTexture(desc.baseColor.texture)) {
		throw std::invalid_argument(
			"CreateMaterial received and invalid texture handle"
		);
	}

	MaterialResource resource{};
	resource.textured = desc;

	VkShaderModule vertex = VK_NULL_HANDLE;
	VkShaderModule fragment = VK_NULL_HANDLE;

	try {
		DescriptorLayoutBuilder layoutBuilder;
		layoutBuilder.add_binding(
			0,
			VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
		);
		resource.textureLayout = layoutBuilder.build(
			_device,
			VK_SHADER_STAGE_FRAGMENT_BIT
		);

		const std::array layouts{resource.textureLayout};
		resource.layout = CreateGraphicsPipelineLayout(
			layouts,
			VK_SHADER_STAGE_VERTEX_BIT,
			sizeof(TexturedPushConstants)
		);

		vertex = CreateShaderModule(
			_device,
			Flit::Vulkan::Detail::TexturedVertexShader
		);
		fragment = CreateShaderModule(
			_device,
			Flit::Vulkan::Detail::TexturedFragmentShader
		);

		PipelineBuilder builder;
		builder.set_shaders(vertex, fragment);
		builder.set_input_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
		builder.set_polygon_mode(VK_POLYGON_MODE_FILL);
		builder.set_cull_mode(VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
		builder.set_multisampling_none();

		switch (desc.blendMode) {
			case Flit::BlendMode::Opaque:
				builder.disable_blending();
				break;
			case Flit::BlendMode::Alpha:
				builder.enable_blending_alphablend();
				builder._colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
				break;
			case Flit::BlendMode::Additive:
				builder.enable_blending_additive();
				break;
		}

		if (desc.depthTest) {
			builder.enable_depthtest(
				desc.depthWrite,
				VK_COMPARE_OP_GREATER_OR_EQUAL
			);
		} else {
			builder.disable_depthtest();
		}

		builder.set_color_attachment_format(_drawImage.imageFormat);
		builder.set_depth_format(_depthImage.imageFormat);
		builder._pipelineLayout = resource.layout;
		builder._vertexInputInfo = {
			.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO
		};

		resource.pipeline = builder.build_pipeline(_device);
		if (resource.pipeline == VK_NULL_HANDLE) {
			throw std::runtime_error(
				"Failed to create textured pipeline"
			);
		}

		materialResources_.emplace_back(resource);
	} catch (...) {
		if (resource.pipeline != VK_NULL_HANDLE) {
			vkDestroyPipeline(_device, resource.pipeline, nullptr);
		}
		if (resource.layout != VK_NULL_HANDLE) {
			vkDestroyPipelineLayout(_device, resource.layout, nullptr);
		}
		if (resource.textureLayout != VK_NULL_HANDLE) {
			vkDestroyDescriptorSetLayout(_device, resource.textureLayout, nullptr);
		}
		if (fragment != VK_NULL_HANDLE) {
			vkDestroyShaderModule(_device, fragment, nullptr);
		}
		if (vertex != VK_NULL_HANDLE) {
			vkDestroyShaderModule(_device, vertex, nullptr);
		}
		throw;
	}

	vkDestroyShaderModule(_device, fragment, nullptr);
	vkDestroyShaderModule(_device, vertex, nullptr);

	return Flit::MaterialHandle{
		.id = static_cast<std::uint32_t>(materialResources_.size())
	};
}

void VulkanRenderer::DestroyMaterial(Flit::MaterialHandle material) {
	const auto* resource = FindMaterial(material);
	if (!resource || !resource->textured.has_value()) {
		return;
	}

	// TODO: Replace with deferred destruction later
	VK_CHECK(vkDeviceWaitIdle(_device));

	vkDestroyPipeline(_device, resource->pipeline, nullptr);
	vkDestroyPipelineLayout(_device, resource->layout, nullptr);
	vkDestroyDescriptorSetLayout(_device, resource->textureLayout, nullptr);
	materialResources_[material.id - 1].reset();
}

void VulkanRenderer::SubmitQuad(const Flit::QuadRenderItem& item) {
	const auto* material = FindMaterial(item.material);
	if (!material || !material->textured.has_value()) {
		throw std::invalid_argument(
			"SubmitQuad requires a textured material"
		);
	}

	const auto& binding = item.baseColorOverride
		? *item.baseColorOverride
		: material->textured->baseColor;

	if (binding.texture.IsValid() && !FindTexture(binding.texture)) {
		throw std::invalid_argument(
			"SubmitQuad received an invalid texture handle"
		);
	}

	submittedQuads_.push_back(item);
}

Flit::FullscreenProgramHandle VulkanRenderer::CreateFullscreenProgram(const Flit::FullscreenProgramDesc& desc) {

	VkShaderModule vertexShader = VK_NULL_HANDLE;
	VkShaderModule fragmentShader = VK_NULL_HANDLE;
	VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;

	try {
		vertexShader = CreateShaderModule(
			_device,
			Flit::Vulkan::Detail::FullscreenVertexShader
		);
		fragmentShader = LoadShaderModuleFromPath(desc.fragmentShaderPath);

		if (!desc.bufferBindings.empty()) {
			DescriptorLayoutBuilder layoutBuilder;

			for (const auto& binding : desc.bufferBindings) {
				VkDescriptorType descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
				switch (binding.type) {
					case Flit::BufferBindingType::Storage:
						descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
						break;
					case Flit::BufferBindingType::Uniform:
						descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
						break;
					case Flit::BufferBindingType::Vertex:
						throw std::runtime_error("Vertex buffers are not valid fullscreen descriptor bindings");
				}

				layoutBuilder.add_binding(binding.binding, descriptorType);
			}

			descriptorSetLayout = layoutBuilder.build(_device, VK_SHADER_STAGE_FRAGMENT_BIT);
		}

		const std::array descriptorLayouts{ descriptorSetLayout };
		const std::span<const VkDescriptorSetLayout> usedLayouts =
			descriptorSetLayout != VK_NULL_HANDLE
				? std::span(descriptorLayouts.data(), 1)
				: std::span<const VkDescriptorSetLayout>{};

		layout = CreateGraphicsPipelineLayout(
			usedLayouts,
			VK_SHADER_STAGE_FRAGMENT_BIT,
			desc.pushConstantSize
		);

		constexpr VkPipelineVertexInputStateCreateInfo vertexInputInfo{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		};

		const VkPipeline pipeline = BuildGraphicsPipeline(
			vertexShader,
			fragmentShader,
			layout,
			Flit::PrimitiveTopology::TriangleList,
			vertexInputInfo,
			false,
			false
		);

		if (pipeline == VK_NULL_HANDLE) {
			throw std::runtime_error("Failed to create fullscreen graphics pipeline");
		}

		vkDestroyShaderModule(_device, vertexShader, nullptr);
		vkDestroyShaderModule(_device, fragmentShader, nullptr);

		fullscreenPrograms_.emplace_back(FullscreenProgramResource{
			.pipeline = pipeline,
			.layout = layout,
			.descriptorSetLayout = descriptorSetLayout,
			.pushConstantSize = desc.pushConstantSize,
			.bufferBindings = std::vector(
				desc.bufferBindings.begin(),
				desc.bufferBindings.end()
			)
		});

		return Flit::FullscreenProgramHandle{
			.id = static_cast<uint32_t>(fullscreenPrograms_.size())
		};
	} catch (...) {
		if (layout != VK_NULL_HANDLE) {
			vkDestroyPipelineLayout(_device, layout, nullptr);
		}
		if (descriptorSetLayout != VK_NULL_HANDLE) {
			vkDestroyDescriptorSetLayout(_device, descriptorSetLayout, nullptr);
		}
		if (vertexShader != VK_NULL_HANDLE) {
			vkDestroyShaderModule(_device, vertexShader, nullptr);
		}
		if (fragmentShader != VK_NULL_HANDLE) {
			vkDestroyShaderModule(_device, fragmentShader, nullptr);
		}
		throw;
	}
}

void VulkanRenderer::DestroyFullscreenProgram(const Flit::FullscreenProgramHandle handle) {
	FullscreenProgramResource* program = FindFullscreenProgram(handle);
	if (!program) {
		return;
	}

	if (program->pipeline != VK_NULL_HANDLE) {
		vkDestroyPipeline(_device, program->pipeline, nullptr);
	}
	if (program->layout != VK_NULL_HANDLE) {
		vkDestroyPipelineLayout(_device, program->layout, nullptr);
	}
	if (program->descriptorSetLayout != VK_NULL_HANDLE) {
		vkDestroyDescriptorSetLayout(_device, program->descriptorSetLayout, nullptr);
	}

	fullscreenPrograms_[handle.id - 1].reset();
}

void VulkanRenderer::SubmitFullscreenPass(const Flit::FullscreenPassDesc& desc) {
	const FullscreenProgramResource* program = FindFullscreenProgram(desc.program);
	if (!program) {
		throw std::runtime_error("SubmitFullscreenPass called with invalid fullscreen program handle");
	}

	if (desc.pushConstantSize != program->pushConstantSize) {
		throw std::runtime_error(std::format(
			"SubmitFullscreenPass push constant size mismatch. Expected {}, got {}",
			program->pushConstantSize,
			desc.pushConstantSize
		));
	}

	for (const auto& expectedBinding : program->bufferBindings) {
		bool found = false;
		for (const auto& providedBinding : desc.bufferBindings) {
			if (providedBinding.binding == expectedBinding.binding) {
				found = true;
				break;
			}
		}

		if (!found) {
			throw std::runtime_error(std::format(
				"SubmitFullscreenPass missing required buffer binding {}",
				expectedBinding.binding
			));
		}
	}

	FullscreenPassSubmission submission{};
	submission.program = desc.program;
	submission.bufferBindings.assign(desc.bufferBindings.begin(), desc.bufferBindings.end());

	if (desc.pushConstantSize > 0) {
		submission.pushConstants.resize(desc.pushConstantSize);
		std::memcpy(submission.pushConstants.data(), desc.pushConstants, desc.pushConstantSize);
	}

	submittedFullscreenPasses_.push_back(std::move(submission));
}

Flit::RenderProgramHandle VulkanRenderer::CreateRenderProgram(const Flit::RenderProgramDesc& desc) {
	if (desc.vertexLayout.stride == 0) {
		throw std::runtime_error("CreateRenderProgram requires a non-zero vertex layout stride");
	}

	VkShaderModule vertexShader = VK_NULL_HANDLE;
	VkShaderModule fragmentShader = VK_NULL_HANDLE;
	VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;

	try {
		vertexShader = LoadShaderModuleFromPath(desc.vertexShaderPath);
		fragmentShader = LoadShaderModuleFromPath(desc.fragmentShaderPath);

		if (!desc.textureBindings.empty()) {
			DescriptorLayoutBuilder layoutBuilder;

			for (const auto& binding : desc.textureBindings) {
				layoutBuilder.add_binding(binding.binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
			}

			descriptorSetLayout = layoutBuilder.build(_device, VK_SHADER_STAGE_FRAGMENT_BIT);
		}

		const std::array descriptorLayouts{ descriptorSetLayout };
		const std::span<const VkDescriptorSetLayout> usedLayouts =
			descriptorSetLayout != VK_NULL_HANDLE
				? std::span(descriptorLayouts.data(), 1)
				: std::span<const VkDescriptorSetLayout>{};

		layout = CreateGraphicsPipelineLayout(
			usedLayouts,
			VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
			desc.pushConstantSize
		);

		std::vector<VkVertexInputAttributeDescription> attributeDescriptions;
		VkVertexInputBindingDescription bindingDescription{};
		const VkPipelineVertexInputStateCreateInfo vertexInputInfo = BuildVertexInputState(
			desc.vertexLayout,
			attributeDescriptions,
			bindingDescription
		);

		const VkPipeline pipeline = BuildGraphicsPipeline(
			vertexShader,
			fragmentShader,
			layout,
			desc.topology,
			vertexInputInfo,
			desc.enableBlending,
			desc.enableDepthTest
		);

		if (pipeline == VK_NULL_HANDLE) {
			throw std::runtime_error("Failed to create render-program graphics pipeline");
		}

		vkDestroyShaderModule(_device, vertexShader, nullptr);
		vkDestroyShaderModule(_device, fragmentShader, nullptr);

		renderPrograms_.emplace_back(RenderProgramResource{
			.pipeline = pipeline,
			.layout = layout,
			.descriptorSetLayout = descriptorSetLayout,
			.topology = desc.topology,
			.pushConstantSize = desc.pushConstantSize,
			.vertexStride = desc.vertexLayout.stride,
			.textureBindings = std::vector(desc.textureBindings.begin(), desc.textureBindings.end())
		});

		return Flit::RenderProgramHandle{
			.id = static_cast<uint32_t>(renderPrograms_.size())
		};
	} catch (...) {
		if (layout != VK_NULL_HANDLE) {
			vkDestroyPipelineLayout(_device, layout, nullptr);
		}
		if (vertexShader != VK_NULL_HANDLE) {
			vkDestroyShaderModule(_device, vertexShader, nullptr);
		}
		if (fragmentShader != VK_NULL_HANDLE) {
			vkDestroyShaderModule(_device, fragmentShader, nullptr);
		}
		throw;
	}
}

void VulkanRenderer::DestroyRenderProgram(const Flit::RenderProgramHandle handle) {
	RenderProgramResource* program = FindRenderProgram(handle);
	if (!program) {
			return;
	}

	if (program->pipeline != VK_NULL_HANDLE) {
		vkDestroyPipeline(_device, program->pipeline, nullptr);
	}

	if (program->layout != VK_NULL_HANDLE) {
		vkDestroyPipelineLayout(_device, program->layout, nullptr);
	}

	if (program->descriptorSetLayout != VK_NULL_HANDLE) {
		vkDestroyDescriptorSetLayout(_device, program->descriptorSetLayout, nullptr);
	}

	renderPrograms_[handle.id - 1].reset();
}

void VulkanRenderer::SubmitDraw(const Flit::RenderDrawDesc &desc) {
	const RenderProgramResource* program = FindRenderProgram(desc.program);
	if (!program) {
		throw std::runtime_error("SubmitDraw called with invalid render program handle");
	}

	const BufferResource* vertexBuffer = FindBuffer(desc.vertexBuffer);
	if (!vertexBuffer) {
		throw std::runtime_error("SubmitDraw called with invalid vertex buffer handle");
	}

	if (desc.pushConstantSize != program->pushConstantSize) {
		throw std::runtime_error(std::format(
			"SubmitDraw push constant size mismatch. Expected {}, got {}",
			program->pushConstantSize,
			desc.pushConstantSize
		));
	}

	for (const auto& expectedBinding : program->textureBindings) {
		bool found = false;
		for (const auto& providedBinding : desc.textureBindings) {
			if (providedBinding.binding == expectedBinding.binding) {
				found = true;
				break;
			}
		}

		if (!found) {
			throw std::runtime_error(std::format(
				"SubmitDraw missing required texture binding {}",
				expectedBinding.binding
			));
		}
	}

	RenderDrawSubmission submission{};
	submission.program = desc.program;
	submission.vertexBuffer = desc.vertexBuffer;
	submission.vertexCount = desc.vertexCount;
	submission.firstVertex = desc.firstVertex;
	submission.textureBindings.assign(desc.textureBindings.begin(), desc.textureBindings.end());

	if (desc.pushConstantSize > 0) {
		submission.pushConstants.resize(desc.pushConstantSize);
		std::memcpy(submission.pushConstants.data(), desc.pushConstants, desc.pushConstantSize);
	}

	submittedRenderDraws_.push_back(std::move(submission));
}

void VulkanRenderer::ClearSubmission() {
	submittedQuads_.clear();
	submittedOpaque_.clear();
	submittedTransparent_.clear();
	submittedModels_.clear();
	submittedRenderDraws_.clear();
	submittedFullscreenPasses_.clear();
}

void VulkanRenderer::RenderFrame() {
	draw();
}

void VulkanRenderer::init(Flit::ServiceRegistry& services) {
	auto* windowService = &services.Require<Flit::ISDLWindowService>();

	_window = windowService->GetRawWindow();
	if (!_window) {
		Flit::LogCritical("Received null window handle!");
		std::abort();
	}

	int w, h;
	SDL_GetWindowSize(_window, &w, &h);
	_windowExtent = { .width = static_cast<uint32_t>(w), .height = static_cast<uint32_t>(h) };

	if (auto* bus = services.Get<Flit::IEventBus>()) {

		bus->Subscribe<Flit::WindowResizeEvent>([this](const Flit::WindowResizeEvent& e) {
			this->resize_requested = true;
		});

		bus->Subscribe<Flit::WindowMinimizedEvent>([this](const Flit::WindowMinimizedEvent&) {
			this->stop_rendering = true;
		});
		bus->Subscribe<Flit::WindowRestoredEvent>([this](const Flit::WindowRestoredEvent&) {
			this->stop_rendering = false;
		});
	}

	// TODO: Make development flag
	constexpr bool validation = true;

	init_vulkan(validation);
	init_swapchain();
	init_commands();
	init_sync_structures();
	init_descriptors();
	init_pipelines();
	init_default_data();

	activeView_ = Flit::RenderView{};
	SetView(activeView_);

	_isInitialized = true;
}

VulkanRenderer::MeshResource* VulkanRenderer::FindMesh(const Flit::MeshHandle handle) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= meshResources_.size() || !meshResources_[index].has_value()) {
		return nullptr;
	}

	return &meshResources_[index].value();
}

const VulkanRenderer::MeshResource* VulkanRenderer::FindMesh(const Flit::MeshHandle handle) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= meshResources_.size() || !meshResources_[index].has_value()) {
		return nullptr;
	}

	return &meshResources_[index].value();
}

VulkanRenderer::ModelResource* VulkanRenderer::FindModel(const Flit::ModelHandle handle) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= modelResources_.size() || !modelResources_[index].has_value()) {
		return nullptr;
	}

	return &modelResources_[index].value();
}

const VulkanRenderer::ModelResource* VulkanRenderer::FindModel(const Flit::ModelHandle handle) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= modelResources_.size() || !modelResources_[index].has_value()) {
		return nullptr;
	}

	return &modelResources_[index].value();
}

VulkanRenderer::MaterialResource* VulkanRenderer::FindMaterial(const Flit::MaterialHandle handle) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= materialResources_.size() || !materialResources_[index].has_value()) {
		return nullptr;
	}

	return &materialResources_[index].value();
}

const VulkanRenderer::MaterialResource* VulkanRenderer::FindMaterial(const Flit::MaterialHandle handle) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= materialResources_.size() || !materialResources_[index].has_value()) {
		return nullptr;
	}

	return &materialResources_[index].value();
}

VulkanRenderer::BufferResource* VulkanRenderer::FindBuffer(const Flit::BufferHandle handle) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= bufferResources_.size() || !bufferResources_[index].has_value()) {
		return nullptr;
	}

	return &bufferResources_[index].value();
}

const VulkanRenderer::BufferResource* VulkanRenderer::FindBuffer(const Flit::BufferHandle handle) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= bufferResources_.size() || !bufferResources_[index].has_value()) {
		return nullptr;
	}

	return &bufferResources_[index].value();
}

VulkanRenderer::TextureResource* VulkanRenderer::FindTexture(const Flit::TextureHandle handle) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= textureResources_.size() || !textureResources_[index].has_value()) {
		return nullptr;
	}

	return &textureResources_[index].value();
}

const VulkanRenderer::TextureResource* VulkanRenderer::FindTexture(const Flit::TextureHandle handle) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= textureResources_.size() || !textureResources_[index].has_value()) {
		return nullptr;
	}

	return &textureResources_[index].value();
}

VulkanRenderer::FullscreenProgramResource* VulkanRenderer::FindFullscreenProgram(
	const Flit::FullscreenProgramHandle handle
) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= fullscreenPrograms_.size() || !fullscreenPrograms_[index].has_value()) {
		return nullptr;
	}

	return &fullscreenPrograms_[index].value();
}

const VulkanRenderer::FullscreenProgramResource* VulkanRenderer::FindFullscreenProgram(
	const Flit::FullscreenProgramHandle handle
) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= fullscreenPrograms_.size() || !fullscreenPrograms_[index].has_value()) {
		return nullptr;
	}

	return &fullscreenPrograms_[index].value();
}

VulkanRenderer::RenderProgramResource* VulkanRenderer::FindRenderProgram(
	const Flit::RenderProgramHandle handle
) {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= renderPrograms_.size() || !renderPrograms_[index].has_value()) {
		return nullptr;
	}

	return &renderPrograms_[index].value();
}

const VulkanRenderer::RenderProgramResource* VulkanRenderer::FindRenderProgram(
	const Flit::RenderProgramHandle handle
) const {
	if (!handle.IsValid()) {
		return nullptr;
	}

	const std::size_t index = handle.id - 1;
	if (index >= renderPrograms_.size() || !renderPrograms_[index].has_value()) {
		return nullptr;
	}

	return &renderPrograms_[index].value();
}

void VulkanRenderer::BuildDrawContextFromSubmission() {
	mainDrawContext.OpaqueSurfaces.clear();
	mainDrawContext.TransparentSurfaces.clear();

	auto appendItems = [this](const std::vector<Flit::RenderItem>& items, bool transparent) {
		for (const auto& item : items) {
			const MeshResource* meshResource = FindMesh(item.mesh);
			if (!meshResource) {
				continue;
			}

			const MaterialResource* overrideMaterial = FindMaterial(item.material);

			if (overrideMaterial && overrideMaterial->textured.has_value()) {
				continue;
			}

			for (const auto& surface : meshResource->mesh->surfaces) {
				RenderObject object{};
				object.indexCount = surface.count;
				object.firstIndex = surface.startIndex;
				object.indexBuffer = meshResource->mesh->meshBuffers.indexBuffer.buffer;
				object.bounds = surface.bounds;
				object.transform = item.transform;
				object.vertexBufferAddress = meshResource->mesh->meshBuffers.vertexBufferAddress;

				if (overrideMaterial) {
					object.material = const_cast<MaterialInstance*>(&overrideMaterial->material);
				} else {
					object.material = &surface.material->data;
				}

				if (transparent || object.material->passType == MaterialPass::Transparent) {
					mainDrawContext.TransparentSurfaces.push_back(object);
				} else {
					mainDrawContext.OpaqueSurfaces.push_back(object);
				}
			}
		}
	};

	appendItems(submittedOpaque_, false);
	appendItems(submittedTransparent_, true);

	for (const Flit::ModelRenderItem& item : submittedModels_) {
		const ModelResource* model = FindModel(item.model);
		if (!model || !model->model) {
			continue;
		}

		model->model->Draw(item.transform, mainDrawContext);
	}
}

void VulkanRenderer::draw_fullscreen_passes(VkCommandBuffer cmd) {
    for (const auto& submission : submittedFullscreenPasses_) {
        const FullscreenProgramResource* program = FindFullscreenProgram(submission.program);
        if (!program) {
            continue;
        }

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, program->pipeline);

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = static_cast<float>(_drawExtent.width);
        viewport.height = static_cast<float>(_drawExtent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.offset = { 0, 0 };
        scissor.extent = _drawExtent;
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        if (program->descriptorSetLayout != VK_NULL_HANDLE) {
            VkDescriptorSet descriptorSet =
                get_current_frame()._frameDescriptors.allocate(_device, program->descriptorSetLayout);

            DescriptorWriter writer;

            for (const auto& binding : submission.bufferBindings) {
                const BufferResource* buffer = FindBuffer(binding.buffer);
                if (!buffer) {
                    throw std::runtime_error(std::format(
                        "Fullscreen pass bound invalid buffer handle at binding {}",
                        binding.binding
                    ));
                }

                VkDescriptorType descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                switch (buffer->type) {
                    case Flit::BufferBindingType::Storage:
                        descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                        break;
                    case Flit::BufferBindingType::Uniform:
                        descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                        break;
                }

                writer.write_buffer(binding.binding, buffer->buffer.buffer, buffer->size, 0, descriptorType);
            }

            writer.update_set(_device, descriptorSet);

            vkCmdBindDescriptorSets(
                cmd,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                program->layout,
                0,
                1,
                &descriptorSet,
                0,
                nullptr
            );
        }

        if (!submission.pushConstants.empty()) {
            vkCmdPushConstants(
                cmd,
                program->layout,
                VK_SHADER_STAGE_FRAGMENT_BIT,
                0,
                static_cast<uint32_t>(submission.pushConstants.size()),
                submission.pushConstants.data()
            );
        }

        vkCmdDraw(cmd, 3, 1, 0, 0);
    }
}

void VulkanRenderer::draw_render_programs(VkCommandBuffer cmd) {
	for (const auto& submission : submittedRenderDraws_) {
		const RenderProgramResource* program = FindRenderProgram(submission.program);
		if (!program) {
			continue;
		}

		const BufferResource* vertexBuffer = FindBuffer(submission.vertexBuffer);
		if (!vertexBuffer) {
			throw std::runtime_error("Render draw submission references invalid vertex buffer");
		}

		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, program->pipeline);

		VkViewport viewport{};
		viewport.x = 0.0f;
		viewport.y = 0.0f;
		viewport.width = static_cast<float>(_drawExtent.width);
		viewport.height = static_cast<float>(_drawExtent.height);
		viewport.minDepth = 0.0f;
		viewport.maxDepth = 1.0f;
		vkCmdSetViewport(cmd, 0, 1, &viewport);

		VkRect2D scissor{};
		scissor.offset = { 0, 0 };
		scissor.extent = _drawExtent;
		vkCmdSetScissor(cmd, 0, 1, &scissor);

		VkBuffer vkVertexBuffer = vertexBuffer->buffer.buffer;
		VkDeviceSize offsets[] = { 0 };
		vkCmdBindVertexBuffers(cmd, 0, 1, &vkVertexBuffer, offsets);

		if (program->descriptorSetLayout != VK_NULL_HANDLE) {
			VkDescriptorSet descriptorSet =
				get_current_frame()._frameDescriptors.allocate(_device, program->descriptorSetLayout);

			DescriptorWriter writer;

			for (const auto& binding : submission.textureBindings) {
				const TextureResource* texture = FindTexture(binding.texture);
				if (!texture) {
					throw std::runtime_error(std::format(
						"Render draw bound invalid texture handle at binding {}",
						binding.binding
					));
				}

				writer.write_image(
					binding.binding,
					texture->image.imageView,
					texture->sampler,
					VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
					VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
				);
			}

			writer.update_set(_device, descriptorSet);

			vkCmdBindDescriptorSets(
				cmd,
				VK_PIPELINE_BIND_POINT_GRAPHICS,
				program->layout,
				0,
				1,
				&descriptorSet,
				0,
				nullptr
			);
		}

		if (!submission.pushConstants.empty()) {
			vkCmdPushConstants(
				cmd,
				program->layout,
				VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
				0,
				static_cast<uint32_t>(submission.pushConstants.size()),
				submission.pushConstants.data()
			);
		}

		vkCmdDraw(cmd, submission.vertexCount, 1, submission.firstVertex, 0);
	}
}

void VulkanRenderer::draw_textured(VkCommandBuffer cmd) {
	VkViewport viewport{};
	viewport.width = static_cast<float>(_drawExtent.width);
	viewport.height = static_cast<float>(_drawExtent.height);
	viewport.maxDepth = 1.0f;
	vkCmdSetViewport(cmd, 0, 1, &viewport);

	VkRect2D scissor{};
	scissor.extent = _drawExtent;
	vkCmdSetScissor(cmd, 0, 1, &scissor);

	const auto drawMeshes = [&](const auto& items) {
		for (const auto& item : items) {
			const auto* material = FindMaterial(item.material);
			if (!material || !material->textured.has_value()) {
				continue;
			}

			const auto* mesh = FindMesh(item.mesh);
			if (!mesh) {
				continue;
			}

			const auto& binding = item.baseColorOverride
				? *item.baseColorOverride
				: material->textured->baseColor;

			draw_textured_item(
				cmd, *material, binding, item.transform,
				glm::vec4{1.0f}, mesh
			);
		}
	};

	drawMeshes(submittedOpaque_);
	drawMeshes(submittedTransparent_);

	for (const auto& item : submittedQuads_) {
		const auto* material = FindMaterial(item.material);
		if (!material || !material->textured.has_value()) {
			continue;
		}

		const auto& binding = item.baseColorOverride
			? *item.baseColorOverride
			: material->textured->baseColor;

		const glm::mat4 local =
			glm::translate(glm::vec3{-item.pivot * item.size, 0.0f}) *
			glm::scale(glm::vec3{item.size, 1.0f});

		draw_textured_item(
			cmd, *material, binding, item.transform * local,
			item.tint, nullptr
		);
	}
}

void VulkanRenderer::draw_textured_item(
	VkCommandBuffer cmd,
	const MaterialResource& material,
	const Flit::TextureBinding& binding,
	const glm::mat4& transform,
	const glm::vec4& tint,
	const MeshResource* mesh
) {
	const auto& desc = *material.textured;

	const TextureResource* texture = nullptr;
	if (binding.texture.IsValid()) {
		texture = FindTexture(binding.texture);
		if (!texture) {
			throw std::runtime_error(
				"Textured draw references a destoryed texture"
			);
		}
	}

	const VkImageView imageView = texture
		? texture->image.imageView
		: _whiteImage.imageView;
	const VkSampler sampler =
		desc.filter == Flit::TextureFilter::Nearest
			? _defaultSamplerNearest
			: _defaultSamplerLinear;

	const VkDescriptorSet set = get_current_frame()._frameDescriptors.allocate(_device, material.textureLayout);

	DescriptorWriter writer;
	writer.write_image(
		0,
		imageView,
		sampler,
		VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
	);
	writer.update_set(_device, set);

	vkCmdBindPipeline(
		cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, material.pipeline
	);
	vkCmdBindDescriptorSets(
		cmd,
		VK_PIPELINE_BIND_POINT_GRAPHICS,
		material.layout,
		0,
		1,
		&set,
		0,
		nullptr
	);

	TexturedPushConstants constants{};
	constants.clipFromLocal = activeView_.proj * activeView_.view * transform;
	constants.tint = desc.tint * tint;
	constants.uvTransform = glm::vec4{
		binding.uvOffset.x, binding.uvOffset.y,
		binding.uvScale.x, binding.uvScale.y
	};

	if (mesh) {
		constants.vertexBuffer = mesh->mesh->meshBuffers.vertexBufferAddress;
	}

	vkCmdPushConstants(
		cmd,
		material.layout,
		VK_SHADER_STAGE_VERTEX_BIT,
		0,
		sizeof(constants),
		&constants
	);

	if (mesh) {
		vkCmdBindIndexBuffer(
			cmd,
			mesh->mesh->meshBuffers.indexBuffer.buffer,
			0,
			VK_INDEX_TYPE_UINT32
		);

		for (const auto& surface : mesh->mesh->surfaces) {
			vkCmdDrawIndexed(
				cmd, surface.count, 1, surface.startIndex, 0, 0
			);
		}
	} else {
		vkCmdDraw(cmd, 6, 1, 0, 0);
	}
}

VkShaderModule VulkanRenderer::LoadShaderModuleFromPath(const std::filesystem::path& shaderPath) const {
	VkShaderModule shaderModule = VK_NULL_HANDLE;

	if (!vkutil::load_shader_module(
		shaderPath.string().c_str(),
		_device,
		&shaderModule
	)) {
		throw std::runtime_error(std::format(
			"Failed to load shader '{}'",
			shaderPath.string()
		));
	}

	return shaderModule;
}

VkPipelineLayout VulkanRenderer::CreateGraphicsPipelineLayout(
	std::span<const VkDescriptorSetLayout> descriptorSetLayouts,
	const VkShaderStageFlags pushConstantStages,
	const std::size_t pushConstantSize
) const {
	VkPipelineLayoutCreateInfo layoutInfo = vkinit::pipeline_layout_create_info();

	if (!descriptorSetLayouts.empty()) {
		layoutInfo.setLayoutCount = static_cast<uint32_t>(descriptorSetLayouts.size());
		layoutInfo.pSetLayouts = descriptorSetLayouts.data();
	}

	VkPushConstantRange pushConstantRange{};
	if (pushConstantSize > 0) {
		if (pushConstantSize > 128) {
			throw std::runtime_error("Graphics pipeline push constants currently limited 128 bytes");
		}

		pushConstantRange.offset = 0;
		pushConstantRange.size = static_cast<uint32_t>(pushConstantSize);
		pushConstantRange.stageFlags = pushConstantStages;
		layoutInfo.pushConstantRangeCount = 1;
		layoutInfo.pPushConstantRanges = &pushConstantRange;
	}

	VkPipelineLayout layout = VK_NULL_HANDLE;
	VK_CHECK(vkCreatePipelineLayout(_device, &layoutInfo, nullptr, &layout));
	return layout;
}

VkPipeline VulkanRenderer::BuildGraphicsPipeline(
	VkShaderModule vertexShader,
	VkShaderModule fragmentShader,
	VkPipelineLayout layout,
	Flit::PrimitiveTopology topology,
	const VkPipelineVertexInputStateCreateInfo &vertexInputInfo,
	bool enableBlending,
	bool enableDepthTest
) const {
	PipelineBuilder pipelineBuilder;
	pipelineBuilder.set_shaders(vertexShader, fragmentShader);
	pipelineBuilder.set_input_topology(ToVkPrimitiveTopology(topology));
	pipelineBuilder.set_polygon_mode(VK_POLYGON_MODE_FILL);
	pipelineBuilder.set_cull_mode(VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
	pipelineBuilder.set_multisampling_none();

	if (enableBlending) {
		pipelineBuilder.enable_blending_additive();
	} else {
		pipelineBuilder.disable_blending();
	}

	if (enableDepthTest) {
		pipelineBuilder.enable_depthtest(true, VK_COMPARE_OP_GREATER_OR_EQUAL);
	} else {
		pipelineBuilder.disable_depthtest();
	}

	pipelineBuilder.set_color_attachment_format(_drawImage.imageFormat);
	pipelineBuilder.set_depth_format(_depthImage.imageFormat);
	pipelineBuilder._pipelineLayout = layout;
	pipelineBuilder._vertexInputInfo = vertexInputInfo;

	return pipelineBuilder.build_pipeline(_device);
}

VkPipelineVertexInputStateCreateInfo VulkanRenderer::BuildVertexInputState(
	const Flit::VertexLayoutDesc &vertexLayout,
	std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
	VkVertexInputBindingDescription &bindingDescription
) const {
	attributeDescriptions.clear();
	attributeDescriptions.reserve(vertexLayout.attributes.size());

	for (const auto& attribute : vertexLayout.attributes) {
		attributeDescriptions.push_back(VkVertexInputAttributeDescription{
			.location = attribute.location,
			.binding = 0,
			.format = ToVkVertexFormat(attribute.format),
			.offset = attribute.offset
		});
	}

	bindingDescription = {};
	bindingDescription.binding = 0;
	bindingDescription.stride = vertexLayout.stride;
	bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

	VkPipelineVertexInputStateCreateInfo vertexInputInfo = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
	};
	vertexInputInfo.vertexBindingDescriptionCount = 1;
	vertexInputInfo.pVertexBindingDescriptions = &bindingDescription;
	vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size());
	vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();

	return vertexInputInfo;
}

void VulkanRenderer::init_vulkan(bool validation = true)
{
	vkb::InstanceBuilder builder;

	auto inst_ret = builder.set_app_name("FlitWork Application")
		.request_validation_layers(validation)
		.require_api_version(1, 3, 0)
		.enable_extension(VK_KHR_DEVICE_GROUP_CREATION_EXTENSION_NAME)
		.set_debug_messenger_severity(VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
		.set_debug_messenger_type(VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT)
		.use_default_debug_messenger()
		.build();

	vkb::Instance vkb_inst = inst_ret.value();

	_instance = vkb_inst.instance;
	_debug_messenger = vkb_inst.debug_messenger;

	uint32_t instance_version = 0;
	vkEnumerateInstanceVersion(&instance_version);
	Flit::LogTrace(std::format("Vulkan Instance Version: {}.{}.{}",
		VK_API_VERSION_MAJOR(instance_version),
		VK_API_VERSION_MINOR(instance_version),
		VK_API_VERSION_PATCH(instance_version)));

	SDL_Vulkan_CreateSurface(_window, _instance, nullptr, &_surface);

	VkPhysicalDeviceVulkan13Features features13{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
	features13.dynamicRendering = true;
	features13.synchronization2 = true;

	VkPhysicalDeviceVulkan12Features features12{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
	features12.bufferDeviceAddress = true;
	features12.descriptorIndexing = true;
	features12.timelineSemaphore = true;
	features12.vulkanMemoryModel = true;
	features12.vulkanMemoryModelDeviceScope = true;
	features12.storageBuffer8BitAccess = true;

	VkPhysicalDeviceFeatures features{};
	features.fragmentStoresAndAtomics = true;
	features.vertexPipelineStoresAndAtomics = true;
	features.shaderInt64 = true;

	vkb::PhysicalDeviceSelector selector{ vkb_inst };
	vkb::PhysicalDevice physicalDevice = selector
		.set_minimum_version(1, 3)
		.set_required_features_13(features13)
		.set_required_features_12(features12)
		.set_required_features(features)
		.add_required_extension(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME)
		.set_surface(_surface)
		.select()
		.value();

	vkb::DeviceBuilder deviceBuilder{ physicalDevice };
	vkb::Device vkbDevice = deviceBuilder.build().value();

	_device = vkbDevice.device;
	_chosenGPU = physicalDevice.physical_device;

	VkPhysicalDeviceProperties properties;
	vkGetPhysicalDeviceProperties(_chosenGPU, &properties);
	Flit::LogTrace(std::format("Vulkan API Version (from device): {}.{}.{}",
		VK_API_VERSION_MAJOR(properties.apiVersion),
		VK_API_VERSION_MINOR(properties.apiVersion),
		VK_API_VERSION_PATCH(properties.apiVersion)));
	Flit::LogTrace(std::format("Driver Version: {}", properties.driverVersion));

	pfnVkQueueSubmit2 = reinterpret_cast<PFN_vkQueueSubmit2>(vkGetDeviceProcAddr(_device, "vkQueueSubmit2"));
	if (!pfnVkQueueSubmit2) {
		Flit::LogCritical("Failed to load vkQueueSubmit2 function pointer!");
		std::abort();
	}

	_graphicsQueue = vkbDevice.get_queue(vkb::QueueType::graphics).value();
	_graphicsQueueFamily = vkbDevice.get_queue_index(vkb::QueueType::graphics).value();

	VmaAllocatorCreateInfo allocatorInfo = {};
	allocatorInfo.physicalDevice = _chosenGPU;
	allocatorInfo.device = _device;
	allocatorInfo.instance = _instance;
	allocatorInfo.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
	vmaCreateAllocator(&allocatorInfo, &_allocator);

	_mainDeletionQueue.push_function([&] {
		vmaDestroyAllocator(_allocator);
		});
}

void VulkanRenderer::create_swapchain(const uint32_t width, const uint32_t height) {

	vkb::SwapchainBuilder swapchainBuilder{ _chosenGPU, _device, _surface };

	_swapchainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;

	vkb::Swapchain vkbSwapchain = swapchainBuilder
		//.use_default_format_selection()
		.set_desired_format(VkSurfaceFormatKHR{ .format = _swapchainImageFormat, .colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR })
		// use vsync present mode
		.set_desired_present_mode(VK_PRESENT_MODE_MAILBOX_KHR)
		.set_desired_extent(width, height)
		.set_desired_min_image_count(FRAME_OVERLAP)
		.add_image_usage_flags(VK_IMAGE_USAGE_TRANSFER_DST_BIT)
		.build()
		.value();

	_swapchainExtent = vkbSwapchain.extent;
	_swapchain = vkbSwapchain.swapchain;

	auto imagesOpt = vkbSwapchain.get_images();
	if (!imagesOpt.has_value() || imagesOpt->empty()) {
		Flit::LogCritical("Failed to retrieve swapchain images!");
		std::abort();
	}
	_swapchainImages = imagesOpt.value();

	auto viewsOpt = vkbSwapchain.get_image_views();
	if (!viewsOpt.has_value() || viewsOpt->empty()) {
		Flit::LogCritical("Failed to retrieve swapchain image views!");
		std::abort();
	}
	_swapchainImageViews = viewsOpt.value();
}

void VulkanRenderer::resize_swapchain() {
	vkDeviceWaitIdle(_device);

	destroy_swapchain();

	int w, h;
	SDL_GetWindowSize(_window, &w, &h);
	_windowExtent.width = w;
	_windowExtent.height = h;

	create_swapchain(_windowExtent.width, _windowExtent.height);
	_imagesInFlight.assign(_swapchainImages.size(), VK_NULL_HANDLE);

	resize_requested = false;
}

void VulkanRenderer::destroy_swapchain() const {
	vkDestroySwapchainKHR(_device, _swapchain, nullptr);

	for (auto _swapchainImageView : _swapchainImageViews) {

		vkDestroyImageView(_device, _swapchainImageView, nullptr);
	}
}

void VulkanRenderer::init_swapchain() {
	int w, h;
	SDL_GetWindowSize(_window, &w, &h);
	Flit::LogTrace(std::format("Creating swapchain of size {} x {}", w, h));
	create_swapchain(static_cast<uint32_t>(w), static_cast<uint32_t>(h));

	VkExtent3D drawImageExtent = {
		2560,
		1440,
		1
	};

	_drawImage.imageFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
	_drawImage.imageExtent = drawImageExtent;

	VkImageUsageFlags drawImageUsages{};
	drawImageUsages |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	drawImageUsages |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	drawImageUsages |= VK_IMAGE_USAGE_STORAGE_BIT;
	drawImageUsages |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

	const VkImageCreateInfo imageCreateInfo = vkinit::image_create_info(_drawImage.imageFormat, drawImageUsages, drawImageExtent);

	VmaAllocationCreateInfo rimg_allocInfo = {};
	rimg_allocInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;
	rimg_allocInfo.requiredFlags = static_cast<VkMemoryPropertyFlags>(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

	vmaCreateImage(_allocator, &imageCreateInfo, &rimg_allocInfo, &_drawImage.image, &_drawImage.allocation, nullptr);

	const VkImageViewCreateInfo imageViewCreateInfo = vkinit::imageview_create_info(_drawImage.imageFormat, _drawImage.image, VK_IMAGE_ASPECT_COLOR_BIT);

	VK_CHECK(vkCreateImageView(_device, &imageViewCreateInfo, nullptr, &_drawImage.imageView));

	_depthImage.imageFormat = VK_FORMAT_D32_SFLOAT;
	_depthImage.imageExtent = drawImageExtent;
	VkImageUsageFlags depthImageUsages{};
	depthImageUsages |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

	const VkImageCreateInfo depthImageCreateInfo = vkinit::image_create_info(_depthImage.imageFormat, depthImageUsages, drawImageExtent);

	vmaCreateImage(_allocator, &depthImageCreateInfo, &rimg_allocInfo, &_depthImage.image, &_depthImage.allocation, nullptr);

	const VkImageViewCreateInfo depthImageViewInfo = vkinit::imageview_create_info(_depthImage.imageFormat, _depthImage.image, VK_IMAGE_ASPECT_DEPTH_BIT);

	VK_CHECK(vkCreateImageView(_device, &depthImageViewInfo, nullptr, &_depthImage.imageView));

	_mainDeletionQueue.push_function([=] {
		vkDestroyImageView(_device, _drawImage.imageView, nullptr);
		vmaDestroyImage(_allocator, _drawImage.image, _drawImage.allocation);

		vkDestroyImageView(_device, _depthImage.imageView, nullptr);
		vmaDestroyImage(_allocator, _depthImage.image, _depthImage.allocation);
		});
}

void VulkanRenderer::init_commands() {
	const VkCommandPoolCreateInfo commandPoolInfo = vkinit::command_pool_create_info(_graphicsQueueFamily, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT);

	for (auto & _frame : _frames) {

		VK_CHECK(vkCreateCommandPool(_device, &commandPoolInfo, nullptr, &_frame._commandPool));

		VkCommandBufferAllocateInfo cmdAllocInfo = vkinit::command_buffer_allocate_info(_frame._commandPool, 1);

		VK_CHECK(vkAllocateCommandBuffers(_device, &cmdAllocInfo, &_frame._mainCommandBuffer));
	}

	VK_CHECK(vkCreateCommandPool(_device, &commandPoolInfo, nullptr, &_immCommandPool));
	VkCommandBufferAllocateInfo cmdAllocInfo = vkinit::command_buffer_allocate_info(_immCommandPool, 1);
	VK_CHECK(vkAllocateCommandBuffers(_device, &cmdAllocInfo, &_immCommandBuffer));

	_mainDeletionQueue.push_function([=] {
		vkDestroyCommandPool(_device, _immCommandPool, nullptr);
		});
}

void VulkanRenderer::init_sync_structures() {
	const VkFenceCreateInfo fenceCreateInfo = vkinit::fence_create_info(VK_FENCE_CREATE_SIGNALED_BIT);
	const VkSemaphoreCreateInfo semaphoreCreateInfo = vkinit::semaphore_create_info();

	for (auto & _frame : _frames) {
		VK_CHECK(vkCreateFence(_device, &fenceCreateInfo, nullptr, &_frame._renderFence));

		VK_CHECK(vkCreateSemaphore(_device, &semaphoreCreateInfo, nullptr, &_frame._swapchainSemaphore));
		VK_CHECK(vkCreateSemaphore(_device, &semaphoreCreateInfo, nullptr, &_frame._renderSemaphore));
	}

	_imagesInFlight.assign(_swapchainImages.size(), VK_NULL_HANDLE);

	VK_CHECK(vkCreateFence(_device, &fenceCreateInfo, nullptr, &_immFence));
	_mainDeletionQueue.push_function([=] { vkDestroyFence(_device, _immFence, nullptr); });
}

void VulkanRenderer::init_descriptors() {
	std::vector<DescriptorAllocatorGrowable::PoolSizeRatio> sizes = {
		{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 },
		{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 },
		{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 },
	};
	globalDescriptorAllocator.init(_device, 1000, sizes);

	{
		DescriptorLayoutBuilder builder;
		builder.add_binding(0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
		_drawImageDescriptorLayout = builder.build(_device, VK_SHADER_STAGE_COMPUTE_BIT);
	}
	{
		DescriptorLayoutBuilder builder;
		builder.add_binding(0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
		_singleImageDescriptorLayout = builder.build(_device, VK_SHADER_STAGE_FRAGMENT_BIT);
	}
	{
		DescriptorLayoutBuilder builder;
		builder.add_binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
		_gpuSceneDataDescriptorLayout = builder.build(_device, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
	}

	_drawImageDescriptors = globalDescriptorAllocator.allocate(_device, _drawImageDescriptorLayout);

	DescriptorWriter writer;
	writer.write_image(0, _drawImage.imageView, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);

	writer.update_set(_device, _drawImageDescriptors);

	_mainDeletionQueue.push_function([&] {
		vkDestroyDescriptorSetLayout(_device, _drawImageDescriptorLayout, nullptr);
		vkDestroyDescriptorSetLayout(_device, _singleImageDescriptorLayout, nullptr);
		vkDestroyDescriptorSetLayout(_device, _gpuSceneDataDescriptorLayout, nullptr);
		globalDescriptorAllocator.destroy_pools(_device);
	});

	for (auto & _frame : _frames) {
		std::vector <DescriptorAllocatorGrowable::PoolSizeRatio> frameSizes = {
			{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3 },
			{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 },
			{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3 },
			{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 },
		};

		_frame._frameDescriptors = DescriptorAllocatorGrowable{};
		_frame._frameDescriptors.init(_device, 1000, frameSizes);

		_mainDeletionQueue.push_function([=, &_frame] {
			_frame._frameDescriptors.destroy_pools(_device);
		});
	}
}

void VulkanRenderer::init_pipelines() {
	metalRoughMaterial.build_pipelines(this);
}

void VulkanRenderer::cleanup() {
    if (_isInitialized) {
        vkDeviceWaitIdle(_device);

    	submittedModels_.clear();
    	modelResources_.clear();
    	loadedScenes.clear();

    	submittedQuads_.clear();
    	for (auto& material : materialResources_) {
    		if (!material || !material->textured.has_value()) {
    			continue;
    		}

    		vkDestroyPipeline(_device, material->pipeline, nullptr);
    		vkDestroyPipelineLayout(_device, material->layout, nullptr);
    		vkDestroyDescriptorSetLayout(_device, material->textureLayout, nullptr);
    	}
    	materialResources_.clear();

        for (auto& program : renderPrograms_) {
            if (!program.has_value()) {
                continue;
            }

            if (program->pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(_device, program->pipeline, nullptr);
            }
            if (program->layout != VK_NULL_HANDLE) {
                vkDestroyPipelineLayout(_device, program->layout, nullptr);
            }
        }
        renderPrograms_.clear();

        for (auto& program : fullscreenPrograms_) {
            if (!program.has_value()) {
                continue;
            }

            if (program->pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(_device, program->pipeline, nullptr);
            }
            if (program->layout != VK_NULL_HANDLE) {
                vkDestroyPipelineLayout(_device, program->layout, nullptr);
            }
            if (program->descriptorSetLayout != VK_NULL_HANDLE) {
                vkDestroyDescriptorSetLayout(_device, program->descriptorSetLayout, nullptr);
            }
        }
        fullscreenPrograms_.clear();

        for (auto& buffer : bufferResources_) {
            if (!buffer.has_value()) {
                continue;
            }

            destroy_buffer(buffer->buffer);
        }
        bufferResources_.clear();

        for (auto& _frame : _frames) {
            vkDestroyCommandPool(_device, _frame._commandPool, nullptr);

            vkDestroyFence(_device, _frame._renderFence, nullptr);
            vkDestroySemaphore(_device, _frame._renderSemaphore, nullptr);
            vkDestroySemaphore(_device, _frame._swapchainSemaphore, nullptr);

            _frame._deletionQueue.flush();
        }

        for (auto& mesh : testMeshes) {
            destroy_buffer(mesh->meshBuffers.indexBuffer);
            destroy_buffer(mesh->meshBuffers.vertexBuffer);
        }

    	for (auto& texture : textureResources_) {
    		if (!texture.has_value()) {
    			continue;
    		}

    		destroy_image(texture->image);
    	}
    	textureResources_.clear();

        _mainDeletionQueue.flush();

        destroy_swapchain();

        globalDescriptorAllocator.destroy_pools(_device);

        vkDestroySurfaceKHR(_instance, _surface, nullptr);
        vkDestroyDevice(_device, nullptr);

        vkb::destroy_debug_utils_messenger(_instance, _debug_messenger);
        vkDestroyInstance(_instance, nullptr);

        _window = nullptr;
    }

    g_renderer = nullptr;
}

void VulkanRenderer::draw() {
	update_scene();

	VK_CHECK(vkWaitForFences(_device, 1, &get_current_frame()._renderFence, true, 1000000000));

	get_current_frame()._deletionQueue.flush();
	get_current_frame()._frameDescriptors.clear_pools(_device);

	uint32_t swapchainImageIndex;
	VkResult e = vkAcquireNextImageKHR(_device, _swapchain, 1000000000, get_current_frame()._swapchainSemaphore, nullptr, &swapchainImageIndex);
	if (e == VK_ERROR_OUT_OF_DATE_KHR) {
		resize_requested = true;
		return;
	}

	if (_imagesInFlight[swapchainImageIndex] != VK_NULL_HANDLE) {
		vkWaitForFences(_device, 1, &_imagesInFlight[swapchainImageIndex], true, UINT64_MAX);
	}
	_imagesInFlight[swapchainImageIndex] = get_current_frame()._renderFence;

	_drawExtent.height = std::min(_swapchainExtent.height, _drawImage.imageExtent.height) * renderScale;
	_drawExtent.width = std::min(_swapchainExtent.width, _drawImage.imageExtent.width) * renderScale;

	VK_CHECK(vkResetFences(_device, 1, &get_current_frame()._renderFence));
	VK_CHECK(vkResetCommandBuffer(get_current_frame()._mainCommandBuffer, 0));

	VkCommandBuffer cmd = get_current_frame()._mainCommandBuffer;

	VkCommandBufferBeginInfo cmdBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	VK_CHECK(vkBeginCommandBuffer(cmd, &cmdBeginInfo));

	vkutil::transition_image(cmd, _drawImage.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
	vkutil::transition_image(cmd, _depthImage.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

	draw_main(cmd);

	vkutil::transition_image(cmd, _drawImage.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	vkutil::transition_image(cmd, _swapchainImages[swapchainImageIndex], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

	vkutil::copy_image_to_image(cmd, _drawImage.image, _swapchainImages[swapchainImageIndex], _drawExtent, _swapchainExtent);
	vkutil::transition_image(cmd, _swapchainImages[swapchainImageIndex], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

	draw_overlay(cmd, _swapchainImageViews[swapchainImageIndex]);

	vkutil::transition_image(cmd, _swapchainImages[swapchainImageIndex], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

	VK_CHECK(vkEndCommandBuffer(cmd));

	VkCommandBufferSubmitInfo cmdinfo = vkinit::command_buffer_submit_info(cmd);

	VkSemaphoreSubmitInfo waitInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT_KHR, get_current_frame()._swapchainSemaphore);
	VkSemaphoreSubmitInfo signalInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, _frames[swapchainImageIndex]._renderSemaphore);

	const VkSubmitInfo2 submit = vkinit::submit_info(&cmdinfo, &signalInfo, &waitInfo);

	VK_CHECK(pfnVkQueueSubmit2(_graphicsQueue, 1, &submit, get_current_frame()._renderFence));

	VkPresentInfoKHR presentInfo = {};
	presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	presentInfo.pNext = nullptr;
	presentInfo.pSwapchains = &_swapchain;
	presentInfo.swapchainCount = 1;

	presentInfo.pWaitSemaphores = &_frames[swapchainImageIndex]._renderSemaphore;
	presentInfo.waitSemaphoreCount = 1;

	presentInfo.pImageIndices = &swapchainImageIndex;

	VkResult presentResult = vkQueuePresentKHR(_graphicsQueue, &presentInfo);
	if (presentResult == VK_ERROR_OUT_OF_DATE_KHR) {
		resize_requested = true;
		return;
	}

	_frameNumber++;
}

void VulkanRenderer::draw_main(const VkCommandBuffer cmd) {
	vkutil::transition_image(cmd, _drawImage.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

	VkClearValue colorClear{};
	colorClear.color = {{
		0.015f,
		0.02f,
		0.03f,
		1.0f
	}};

	VkClearValue depthClear;
	depthClear.depthStencil.depth = 0.f;
	VkRenderingAttachmentInfo colorAttachment = vkinit::attachment_info(_drawImage.imageView, &colorClear, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	VkRenderingAttachmentInfo depthAttachment = vkinit::depth_attachment_info(_depthImage.imageView, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
	depthAttachment.clearValue = depthClear;
	depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;

	VkRenderingInfo renderInfo = vkinit::rendering_info(_drawExtent, &colorAttachment, &depthAttachment);

	vkCmdBeginRendering(cmd, &renderInfo);
	auto start = std::chrono::system_clock::now();

	draw_fullscreen_passes(cmd);
	draw_geometry(cmd);
	draw_textured(cmd);
	draw_render_programs(cmd);

	auto end = std::chrono::system_clock::now();
	auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

	stats.mesh_draw_time = elapsed.count() / 1000.f;

	vkCmdEndRendering(cmd);
}

void VulkanRenderer::draw_geometry(VkCommandBuffer cmd) {

	stats.drawcall_count = 0;
	stats.triangle_count = 0;

	auto start = std::chrono::system_clock::now();

	std::vector<uint32_t> opaque_draws;
	opaque_draws.reserve(mainDrawContext.OpaqueSurfaces.size());

	for (uint32_t i = 0; i < mainDrawContext.OpaqueSurfaces.size(); i++) {
		 if (is_visible(mainDrawContext.OpaqueSurfaces[i], sceneData.viewproj)) {
		 	opaque_draws.push_back(i);
		}
	}

	std::sort(opaque_draws.begin(), opaque_draws.end(), [&](const auto& iA, const auto& iB) {
		const RenderObject& A = mainDrawContext.OpaqueSurfaces[iA];
		const RenderObject& B = mainDrawContext.OpaqueSurfaces[iB];
		if (A.material == B.material) {
			return A.indexBuffer < B.indexBuffer;
		}
		return A.material < B.material;
	});

	AllocatedBuffer gpuSceneDataBuffer = create_buffer(sizeof(GPUSceneData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);

	get_current_frame()._deletionQueue.push_function([=, this] {
		destroy_buffer(gpuSceneDataBuffer);
	});

	auto* sceneUniformData = static_cast<GPUSceneData *>(gpuSceneDataBuffer.allocation->GetMappedData());
	*sceneUniformData = sceneData;

	const VkDescriptorSet globalDescriptor = get_current_frame()._frameDescriptors.allocate(_device, _gpuSceneDataDescriptorLayout);

	DescriptorWriter writer;
	writer.write_buffer(0, gpuSceneDataBuffer.buffer, sizeof(GPUSceneData), 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
	writer.update_set(_device, globalDescriptor);

	const MaterialPipeline* lastPipeline = nullptr;
	const MaterialInstance* lastMaterial = nullptr;
	VkBuffer lastIndexBuffer = VK_NULL_HANDLE;

	auto draw = [&](const RenderObject& r) {
		if (r.material != lastMaterial) {
			lastMaterial = r.material;
			if (r.material->pipeline != lastPipeline) {

				lastPipeline = r.material->pipeline;
				vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r.material->pipeline->pipeline);
				vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r.material->pipeline->layout, 0, 1,
					&globalDescriptor, 0, nullptr);

				VkViewport viewport = {};
				viewport.x = 0;
				viewport.y = 0;
				viewport.width = static_cast<float>(_drawExtent.width);
				viewport.height = static_cast<float>(_drawExtent.height);
				viewport.minDepth = 0.f;
				viewport.maxDepth = 1.f;

				vkCmdSetViewport(cmd, 0, 1, &viewport);

				VkRect2D scissor = {};
				scissor.offset.x = 0;
				scissor.offset.y = 0;
				scissor.extent.width = _drawExtent.width;
				scissor.extent.height = _drawExtent.height;

				vkCmdSetScissor(cmd, 0, 1, &scissor);
			}

			vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r.material->pipeline->layout, 1, 1,
				&r.material->materialSet, 0, nullptr);
		}
		if (r.indexBuffer != lastIndexBuffer) {
			lastIndexBuffer = r.indexBuffer;
			vkCmdBindIndexBuffer(cmd, r.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
		}

		GPUDrawPushConstants pushConstants{};
		pushConstants.vertexBuffer = r.vertexBufferAddress;
		pushConstants.worldMatrix = r.transform;
		vkCmdPushConstants(cmd, r.material->pipeline->layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(GPUDrawPushConstants), &pushConstants);

		vkCmdDrawIndexed(cmd, r.indexCount, 1, r.firstIndex, 0, 0);

		stats.drawcall_count++;
		stats.triangle_count += r.indexCount / 3;
	};

	for (auto& r : opaque_draws) {
		draw(mainDrawContext.OpaqueSurfaces[r]);
	}

	for (auto& r : mainDrawContext.TransparentSurfaces) {
		draw(r);
	}

	mainDrawContext.OpaqueSurfaces.clear();
	mainDrawContext.TransparentSurfaces.clear();

	const auto end = std::chrono::system_clock::now();

	const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
	stats.mesh_draw_time = elapsed.count() / 1000.f;
}

void VulkanRenderer::draw_overlay(VkCommandBuffer cmd, VkImageView targetImageView) const {
	if (!overlayCallback_) {
		return;
	}

	VkRenderingAttachmentInfo colorAttachment =
		vkinit::attachment_info(
			targetImageView,
			nullptr,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
		);

	const VkRenderingInfo renderInfo =
		vkinit::rendering_info(
			_swapchainExtent,
			&colorAttachment,
			nullptr
		);

	vkCmdBeginRendering(cmd, &renderInfo);
	overlayCallback_(cmd);
	vkCmdEndRendering(cmd);
}

void VulkanRenderer::Step() {
	const auto start = std::chrono::system_clock::now();

	if (stop_rendering) {
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		return;
	}

	if (resize_requested) {
		resize_swapchain();
	}

	draw();

	const auto end = std::chrono::system_clock::now();
	const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
	stats.frametime = elapsed.count() / 1000.f;
}

void VulkanRenderer::immediate_submit(std::function<void(VkCommandBuffer cmd)>&& function) const {
	VK_CHECK(vkResetFences(_device, 1, &_immFence));
	VK_CHECK(vkResetCommandBuffer(_immCommandBuffer, 0));

	VkCommandBuffer cmd = _immCommandBuffer;
	const VkCommandBufferBeginInfo cmdBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

	VK_CHECK(vkBeginCommandBuffer(cmd, &cmdBeginInfo));

	function(cmd);

	VK_CHECK(vkEndCommandBuffer(cmd));

	VkCommandBufferSubmitInfo cmdInfo = vkinit::command_buffer_submit_info(cmd);
	const VkSubmitInfo2 submit = vkinit::submit_info(&cmdInfo, nullptr, nullptr);

	VK_CHECK(pfnVkQueueSubmit2(_graphicsQueue, 1, &submit, _immFence));
	VK_CHECK(vkWaitForFences(_device, 1, &_immFence, true, 9999999999));
}

AllocatedBuffer VulkanRenderer::create_buffer(size_t allocSize, VkBufferUsageFlags usage, VmaMemoryUsage memoryUsage) const {
	VkBufferCreateInfo bufferInfo = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
	bufferInfo.pNext = nullptr;
	bufferInfo.size = allocSize;

	bufferInfo.usage = usage;

	VmaAllocationCreateInfo vmaallocInfo = {};
	vmaallocInfo.usage = memoryUsage;
	vmaallocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;
	AllocatedBuffer newBuffer{};

	VK_CHECK(vmaCreateBuffer(_allocator, &bufferInfo, &vmaallocInfo, &newBuffer.buffer, &newBuffer.allocation,
		&newBuffer.info));

	return newBuffer;
}

void VulkanRenderer::destroy_buffer(const AllocatedBuffer& buffer) const {
	vmaDestroyBuffer(_allocator, buffer.buffer, buffer.allocation);
}

GPUMeshBuffers VulkanRenderer::uploadMesh(std::span<const uint32_t> indices, std::span<const Flit::Vertex> vertices) const {
	const size_t vertexBufferSize = vertices.size() * sizeof(Flit::Vertex);
	const size_t indexBufferSize = indices.size() * sizeof(uint32_t);

	GPUMeshBuffers newSurface{};

	newSurface.vertexBuffer = create_buffer(vertexBufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY);

	VkBufferDeviceAddressInfo deviceAddressInfo{ .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = newSurface.vertexBuffer.buffer };
	newSurface.vertexBufferAddress = vkGetBufferDeviceAddress(_device, &deviceAddressInfo);

	newSurface.indexBuffer = create_buffer(indexBufferSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		VMA_MEMORY_USAGE_GPU_ONLY);

	AllocatedBuffer staging = create_buffer(vertexBufferSize + indexBufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);

	void* data = staging.allocation->GetMappedData();

	memcpy(data, vertices.data(), vertexBufferSize);
	memcpy(static_cast<char*>(data) + vertexBufferSize, indices.data(), indexBufferSize);

	immediate_submit([&](VkCommandBuffer cmd) {
		VkBufferCopy vertexCopy{};
		vertexCopy.dstOffset = 0;
		vertexCopy.srcOffset = 0;
		vertexCopy.size = vertexBufferSize;

		vkCmdCopyBuffer(cmd, staging.buffer, newSurface.vertexBuffer.buffer, 1, &vertexCopy);

		VkBufferCopy indexCopy{};
		indexCopy.dstOffset = 0;
		indexCopy.srcOffset = vertexBufferSize;
		indexCopy.size = indexBufferSize;

		vkCmdCopyBuffer(cmd, staging.buffer, newSurface.indexBuffer.buffer, 1, &indexCopy);
		});

	destroy_buffer(staging);

	return newSurface;
}

void VulkanRenderer::update_scene() {
	const auto start = std::chrono::system_clock::now();

	BuildDrawContextFromSubmission();

	const auto end = std::chrono::system_clock::now();
	const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
	stats.scene_update_time = elapsed.count() / 1000.f;
}

void VulkanRenderer::init_default_data() {
	uint32_t white = glm::packUnorm4x8(glm::vec4(1, 1, 1, 1));
	_whiteImage = create_image(&white, VkExtent3D{ 1, 1, 1 }, VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_USAGE_SAMPLED_BIT);

	uint32_t grey = glm::packUnorm4x8(glm::vec4(0.66f, 0.66f, 0.66f, 1));
	_greyImage = create_image(&grey, VkExtent3D{ 1, 1, 1 }, VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_USAGE_SAMPLED_BIT);

	uint32_t black = glm::packUnorm4x8(glm::vec4(0, 0, 0, 0));
	_blackImage = create_image(&black, VkExtent3D{ 1, 1, 1 }, VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_USAGE_SAMPLED_BIT);

	// Checkerboard image
	uint32_t magenta = glm::packUnorm4x8(glm::vec4(1, 0, 1, 1));
	std::array<uint32_t, 16 * 16 > pixels; //for 16x16 checkerboard texture
	for (int x = 0; x < 16; x++) {
		for (int y = 0; y < 16; y++) {
			pixels[y * 16 + x] = ((x % 2) ^ (y % 2)) ? magenta : black;
		}
	}
	_errorCheckerboardImage = create_image(pixels.data(), VkExtent3D{ 16, 16, 1 }, VK_FORMAT_R8G8B8A8_UNORM,
		VK_IMAGE_USAGE_SAMPLED_BIT);

	VkSamplerCreateInfo sampl = { .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };

	sampl.magFilter = VK_FILTER_NEAREST;
	sampl.minFilter = VK_FILTER_NEAREST;

	vkCreateSampler(_device, &sampl, nullptr, &_defaultSamplerNearest);

	sampl.magFilter = VK_FILTER_LINEAR;
	sampl.minFilter = VK_FILTER_LINEAR;
	vkCreateSampler(_device, &sampl, nullptr, &_defaultSamplerLinear);

	_mainDeletionQueue.push_function([&] {
		vkDestroySampler(_device, _defaultSamplerNearest, nullptr);
		vkDestroySampler(_device, _defaultSamplerLinear, nullptr);

		destroy_image(_whiteImage);
		destroy_image(_greyImage);
		destroy_image(_blackImage);
		destroy_image(_errorCheckerboardImage);
		});

	GLTFMetallic_Roughness::MaterialResources materialResources;
	materialResources.colorImage = _whiteImage;
	materialResources.colorSampler = _defaultSamplerLinear;
	materialResources.metalRoughImage = _whiteImage;
	materialResources.metalRoughSampler = _defaultSamplerLinear;

	AllocatedBuffer materialConstants = create_buffer(sizeof(GLTFMetallic_Roughness::MaterialConstants), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);

	GLTFMetallic_Roughness::MaterialConstants* sceneUniformData = (GLTFMetallic_Roughness::MaterialConstants*)materialConstants.allocation->GetMappedData();
	sceneUniformData->colorFactors = glm::vec4{ 1,1,1,1 };
	sceneUniformData->metal_rough_factors = glm::vec4{ 1,0.5,0,0 };

	_mainDeletionQueue.push_function([=, this] {
		destroy_buffer(materialConstants);
		});

	materialResources.dataBuffer = materialConstants.buffer;
	materialResources.dataBufferOffset = 0;

	defaultData = metalRoughMaterial.write_material(_device, MaterialPass::MainColor, materialResources, globalDescriptorAllocator);

	for (auto& m : testMeshes) {
		std::shared_ptr<MeshNode> newNode = std::make_shared<MeshNode>();
		newNode->mesh = m;

		newNode->localTransform = glm::mat4{ 1.f };
		newNode->worldTransform = glm::mat4{ 1.f };

		for (auto& s : newNode->mesh->surfaces) {
			s.material = std::make_shared<GLTFMaterial>(defaultData);
		}

		loadedNodes[m->name] = std::move(newNode);
	}
}

AllocatedImage VulkanRenderer::create_image(VkExtent3D size, VkFormat format, VkImageUsageFlags usage, bool mipmapped) {
	AllocatedImage newImage;
	newImage.imageFormat = format;
	newImage.imageExtent = size;

	VkImageCreateInfo img_info = vkinit::image_create_info(format, usage, size);
	if (mipmapped) {
		img_info.mipLevels = static_cast<uint32_t>(std::floor(std::log2(std::max(size.width, size.height)))) + 1;
	}

	VmaAllocationCreateInfo allocinfo = {};
	allocinfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;
	allocinfo.requiredFlags = VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

	VK_CHECK(vmaCreateImage(_allocator, &img_info, &allocinfo, &newImage.image, &newImage.allocation, nullptr));

	VkImageAspectFlags aspectFlag = VK_IMAGE_ASPECT_COLOR_BIT;
	if (format == VK_FORMAT_D32_SFLOAT) {
		aspectFlag = VK_IMAGE_ASPECT_DEPTH_BIT;
	}

	VkImageViewCreateInfo view_info = vkinit::imageview_create_info(format, newImage.image, aspectFlag);
	view_info.subresourceRange.levelCount = img_info.mipLevels;

	VK_CHECK(vkCreateImageView(_device, &view_info, nullptr, &newImage.imageView));

	return newImage;
}

AllocatedImage VulkanRenderer::create_image(void* data, VkExtent3D size, VkFormat format, VkImageUsageFlags usage, bool mipmapped) {
	size_t data_size = size.depth * size.width * size.height * 4;
	AllocatedBuffer uploadbuffer = create_buffer(data_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);

	memcpy(uploadbuffer.info.pMappedData, data, data_size);

	AllocatedImage new_image = create_image(size, format, usage | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, mipmapped);

	immediate_submit([&](VkCommandBuffer cmd) {
		vkutil::transition_image(cmd, new_image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

		VkBufferImageCopy copyRegion = {};
		copyRegion.bufferOffset = 0;
		copyRegion.bufferRowLength = 0;
		copyRegion.bufferImageHeight = 0;

		copyRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		copyRegion.imageSubresource.mipLevel = 0;
		copyRegion.imageSubresource.baseArrayLayer = 0;
		copyRegion.imageSubresource.layerCount = 1;
		copyRegion.imageExtent = size;

		vkCmdCopyBufferToImage(cmd, uploadbuffer.buffer, new_image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
			&copyRegion);

		if (mipmapped) {
			vkutil::generate_mipmaps(cmd, new_image.image, VkExtent2D{ new_image.imageExtent.width,new_image.imageExtent.height });
		}
		else {
			vkutil::transition_image(cmd, new_image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		}
		});

	destroy_buffer(uploadbuffer);

	return new_image;
}

void VulkanRenderer::destroy_image(const AllocatedImage& img) {
	vkDestroyImageView(_device, img.imageView, nullptr);
	vmaDestroyImage(_allocator, img.image, img.allocation);
}

void GLTFMetallic_Roughness::build_pipelines(VulkanRenderer* renderer) {
	VkShaderModule meshFragShader = CreateShaderModule(
		renderer->_device,
		Flit::Vulkan::Detail::MeshFragmentShader
	);

	VkShaderModule meshVertexShader = VK_NULL_HANDLE;
	try {
		meshVertexShader = CreateShaderModule(
		renderer->_device,
		Flit::Vulkan::Detail::MeshVertexShader
	);
	} catch (...) {
		vkDestroyShaderModule(renderer->_device, meshFragShader, nullptr);
		throw;
	}

	VkPushConstantRange matrixRange{};
	matrixRange.offset = 0;
	matrixRange.size = sizeof(GPUDrawPushConstants);
	matrixRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

	DescriptorLayoutBuilder layoutBuilder;
	layoutBuilder.add_binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
	layoutBuilder.add_binding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
	layoutBuilder.add_binding(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);

	materialLayout = layoutBuilder.build(renderer->_device, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);

	VkDescriptorSetLayout layouts[] = { renderer->_gpuSceneDataDescriptorLayout, materialLayout };

	VkPipelineLayoutCreateInfo mesh_layout_info = vkinit::pipeline_layout_create_info();
	mesh_layout_info.setLayoutCount = 2;
	mesh_layout_info.pSetLayouts = layouts;
	mesh_layout_info.pPushConstantRanges = &matrixRange;
	mesh_layout_info.pushConstantRangeCount = 1;

	VkPipelineLayout newLayout;
	VK_CHECK(vkCreatePipelineLayout(renderer->_device, &mesh_layout_info, nullptr, &newLayout));

	opaquePipeline.layout = newLayout;
	transparentPipeline.layout = newLayout;

	renderer->_mainDeletionQueue.push_function([=, this] {
		vkDestroyPipelineLayout(renderer->_device, newLayout, nullptr);
		vkDestroyDescriptorSetLayout(renderer->_device, materialLayout, nullptr);
		});

	PipelineBuilder pipelineBuilder;
	pipelineBuilder.set_shaders(meshVertexShader, meshFragShader);
	pipelineBuilder.set_input_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
	pipelineBuilder.set_polygon_mode(VK_POLYGON_MODE_FILL);
	pipelineBuilder.set_cull_mode(VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
	pipelineBuilder.set_multisampling_none();
	pipelineBuilder.disable_blending();
	pipelineBuilder.enable_depthtest(true, VK_COMPARE_OP_GREATER_OR_EQUAL);


	pipelineBuilder.set_color_attachment_format(renderer->_drawImage.imageFormat);
	pipelineBuilder.set_depth_format(renderer->_depthImage.imageFormat);

	pipelineBuilder._pipelineLayout = newLayout;
	pipelineBuilder._vertexInputInfo = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };

	opaquePipeline.pipeline = pipelineBuilder.build_pipeline(renderer->_device);
	renderer->_mainDeletionQueue.push_function([=, this] {
		vkDestroyPipeline(renderer->_device, opaquePipeline.pipeline, nullptr);
	});

	pipelineBuilder.enable_blending_additive();

	pipelineBuilder.enable_depthtest(false, VK_COMPARE_OP_GREATER_OR_EQUAL);

	transparentPipeline.pipeline = pipelineBuilder.build_pipeline(renderer->_device);
	renderer->_mainDeletionQueue.push_function([=, this] {
		vkDestroyPipeline(renderer->_device, transparentPipeline.pipeline, nullptr);
	});

	vkDestroyShaderModule(renderer->_device, meshFragShader, nullptr);
	vkDestroyShaderModule(renderer->_device, meshVertexShader, nullptr);
}

MaterialInstance GLTFMetallic_Roughness::write_material(VkDevice device, MaterialPass pass, const MaterialResources& resources, DescriptorAllocatorGrowable& descriptorAllocator) {
	MaterialInstance matData{};
	matData.passType = pass;
	if (pass == MaterialPass::Transparent) {
		matData.pipeline = &transparentPipeline;
	}
	else {
		matData.pipeline = &opaquePipeline;
	}

	matData.materialSet = descriptorAllocator.allocate(device, materialLayout);

	writer.clear();
	writer.write_buffer(0, resources.dataBuffer, sizeof(MaterialConstants), resources.dataBufferOffset, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
	writer.write_image(1, resources.colorImage.imageView, resources.colorSampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
	writer.write_image(2, resources.metalRoughImage.imageView, resources.metalRoughSampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);

	writer.update_set(device, matData.materialSet);

	return matData;
}

void MeshNode::Draw(const glm::mat4& topMatrix, DrawContext& ctx) {
	const glm::mat4 nodeMatrix = topMatrix * worldTransform;

	for (auto&[startIndex, count, bounds, material] : mesh->surfaces) {
		RenderObject def{};
		def.indexCount = count;
		def.firstIndex = startIndex;
		def.indexBuffer = mesh->meshBuffers.indexBuffer.buffer;
		def.material = &material->data;
		def.bounds = bounds;
		def.transform = nodeMatrix;
		def.vertexBufferAddress = mesh->meshBuffers.vertexBufferAddress;

		if (material->data.passType == MaterialPass::Transparent) {
			ctx.TransparentSurfaces.push_back(def);
		}
		else {
			ctx.OpaqueSurfaces.push_back(def);
		}
	}

	// recurse down
	Node::Draw(topMatrix, ctx);
}
