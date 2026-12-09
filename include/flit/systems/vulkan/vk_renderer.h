#pragma once

#include <filesystem>
#include <ranges>
#include <vk_mem_alloc.h>

#include "vk_loader.h"
#include "vk_types.h"
#include "vk_descriptors.h"

#include "flit/systems/sdl/SDLSystem.h"
#include "flit/core/system/System.h"
#include "flit/systems/vulkan/IVulkanBackend.h"
#include "flit/core/rendering/IRenderer.h"
#include "flit/systems/vulkan/IVulkanOverlayHost.h"

// TODO: improve using arrays of VkHandles then delete those DeletionQueue
struct DeletionQueue {
	std::deque<std::function<void()>> deletors;

	void push_function(std::function<void()>&& function) {
		deletors.push_back(function);
	}

	void flush() {
		for (auto & deletor : std::ranges::reverse_view(deletors)) {
			deletor();
		}

		deletors.clear();
	}
};

struct FrameData {
	VkCommandPool _commandPool;
	VkCommandBuffer _mainCommandBuffer;
	VkSemaphore _swapchainSemaphore, _renderSemaphore;
	VkFence _renderFence;

	DeletionQueue _deletionQueue;
	DescriptorAllocatorGrowable _frameDescriptors;
};

constexpr unsigned int FRAME_OVERLAP = 3;

struct GLTFMetallic_Roughness {
	MaterialPipeline opaquePipeline;
	MaterialPipeline transparentPipeline;

	VkDescriptorSetLayout materialLayout;

	struct MaterialConstants {
		glm::vec4 colorFactors;
		glm::vec4 metal_rough_factors;

		glm::vec4 extra[14]; // 56 bytes, as padding for uniform buffers
	};

	struct MaterialResources {
		AllocatedImage colorImage;
		VkSampler colorSampler;
		AllocatedImage metalRoughImage;
		VkSampler metalRoughSampler;
		VkBuffer dataBuffer;
		uint32_t dataBufferOffset;
	};

	DescriptorWriter writer;

	void build_pipelines(VulkanRenderer *renderer);
	void clear_resources(VkDevice device);

	MaterialInstance write_material(VkDevice device, MaterialPass pass, const MaterialResources& resources, DescriptorAllocatorGrowable& descriptorAllocator);
};

struct RenderObject {
	uint32_t indexCount;
	uint32_t firstIndex;
	VkBuffer indexBuffer;

	MaterialInstance* material;
	Bounds bounds;
	glm::mat4 transform;
	VkDeviceAddress vertexBufferAddress;
};

struct DrawContext {
	std::vector<RenderObject> OpaqueSurfaces;
	std::vector<RenderObject> TransparentSurfaces;
};

struct MeshNode : Node {
	std::shared_ptr<MeshAsset> mesh;
	void Draw(const glm::mat4& topMatrix, DrawContext& ctx) override;
};

struct RendererStats {
	float frametime;
	int triangle_count;
	int drawcall_count;
	float scene_update_time;
	float mesh_draw_time;
};

namespace Flit::Vulkan { std::unique_ptr<System> CreateSystem(); }

namespace Flit { class ServiceRegistry; }

class VulkanRenderer
	: public Flit::IVulkanBackend,
	  public Flit::IRenderer,
	  public Flit::IVulkanOverlayHost {
public:

	// IVulkanBackend -----------------------------------------------

    VkInstance GetInstance() const override { return _instance; }
    VkPhysicalDevice GetPhysicalDevice() const override { return _chosenGPU; }
    VkDevice GetDevice() const override { return _device; }
    VkQueue GetGraphicsQueue() const override { return _graphicsQueue; }
    uint32_t GetGraphicsQueueFamily() const override { return _graphicsQueueFamily; }
    VkFormat GetSwapchainFormat() const override { return _swapchainImageFormat; }

    void ImmediateSubmit(std::function<void(VkCommandBuffer)>&& func) override {
        immediate_submit(std::move(func));
    }

	// IRenderer ----------------------------------------------------

    Flit::MeshHandle CreateMesh(const Flit::MeshDesc &desc) override;
    void DestroyMesh(Flit::MeshHandle handle) override;

	Flit::ModelHandle LoadModel(const std::filesystem::path& path) override;
	void DestroyModel(Flit::ModelHandle handle) override;
	void SubmitModel(const Flit::ModelRenderItem &item) override;

	Flit::TextureHandle CreateTexture(const Flit::TextureDesc& desc) override;
	void DestroyTexture(Flit::TextureHandle handle) override;

	Flit::MaterialHandle CreateMaterial(const Flit::MaterialDesc& desc) override;
	void DestroyMaterial(Flit::MaterialHandle material) override;
	void SubmitQuad(const Flit::QuadRenderItem& item) override;

	Flit::BufferHandle CreateBuffer(Flit::BufferBindingType type, std::size_t size, const void *data) override;
	void UpdateBuffer(Flit::BufferHandle handle, const void *data, std::size_t size, std::size_t offset) override;
	void DestroyBuffer(Flit::BufferHandle handle) override;

    void SetView(const Flit::RenderView& view) override;
    void SubmitOpaque(const Flit::RenderItem& item) override;
    void SubmitTransparent(const Flit::RenderItem& item) override;

	Flit::FullscreenProgramHandle CreateFullscreenProgram(const Flit::FullscreenProgramDesc &desc) override;
	void DestroyFullscreenProgram(Flit::FullscreenProgramHandle handle) override;
	void SubmitFullscreenPass(const Flit::FullscreenPassDesc &desc) override;

	Flit::RenderProgramHandle CreateRenderProgram(const Flit::RenderProgramDesc &desc) override;
	void DestroyRenderProgram(Flit::RenderProgramHandle handle) override;
	void SubmitDraw(const Flit::RenderDrawDesc &desc) override;

    void ClearSubmission() override;
    void RenderFrame() override;

	// IVulkanOverlayHost -------------------------------------------

	void SetOverlayCallback(Flit::VulkanOverlayCallback callback) override {
		overlayCallback_ = std::move(callback);
	}

	void ClearOverlayCallback() override {
		overlayCallback_ = {};
	}

    PFN_vkQueueSubmit2 pfnVkQueueSubmit2;
    FrameData _frames[FRAME_OVERLAP];
    std::vector<VkFence> _imagesInFlight;

    FrameData& get_current_frame() { return _frames[_frameNumber % FRAME_OVERLAP]; };

    std::unordered_map<std::string, std::shared_ptr<LoadedGLTF>> loadedScenes;

    // Default Textures
    AllocatedImage _whiteImage;
    AllocatedImage _blackImage;
    AllocatedImage _greyImage;
    AllocatedImage _errorCheckerboardImage;

    VkSampler _defaultSamplerLinear;
    VkSampler _defaultSamplerNearest;

    VkDescriptorSetLayout _singleImageDescriptorLayout;

    VkQueue _graphicsQueue;
    uint32_t _graphicsQueueFamily;

    RendererStats stats;

    VkInstance _instance;
    VkDebugUtilsMessengerEXT _debug_messenger;
    VkPhysicalDevice _chosenGPU;
    VkDevice _device;
    VkSurfaceKHR _surface;

    MaterialInstance defaultData;
    GLTFMetallic_Roughness metalRoughMaterial;

    VkSwapchainKHR _swapchain;
    VkFormat _swapchainImageFormat;

    std::vector<VkImage> _swapchainImages;
    std::vector<VkImageView> _swapchainImageViews;
    VkExtent2D _swapchainExtent;

    DescriptorAllocatorGrowable globalDescriptorAllocator;

    std::vector<std::shared_ptr<MeshAsset>> testMeshes;

    VkPipelineLayout _meshPipelineLayout;
    VkPipeline _meshPipeline;

    VkDescriptorSet _drawImageDescriptors;
    VkDescriptorSetLayout _drawImageDescriptorLayout;

    DeletionQueue _mainDeletionQueue;

    GPUSceneData sceneData;

    VkDescriptorSetLayout _gpuSceneDataDescriptorLayout;

    VmaAllocator _allocator;

    VkFence _immFence;
    VkCommandBuffer _immCommandBuffer;
    VkCommandPool _immCommandPool;

    bool _isInitialized{ false };
    bool resize_requested{ false };
    int _frameNumber{ 0 };
    bool stop_rendering{ false };
    VkExtent2D _windowExtent{ 1700, 900 };
    VkExtent2D _drawExtent;
    float renderScale = 1.f;

    static VulkanRenderer& Get();

    AllocatedImage _drawImage;
    AllocatedImage _depthImage;

    DrawContext mainDrawContext;
    std::unordered_map<std::string, std::shared_ptr<Node>> loadedNodes;

    void init(Flit::ServiceRegistry& services);
    void cleanup();

    void draw();
    void draw_main(VkCommandBuffer cmd);
    void draw_geometry(VkCommandBuffer cmd);
	void draw_overlay(VkCommandBuffer cmd, VkImageView targetImageView) const;

    void Step();
    bool Running() const { return !bQuit; }

    void update_scene();

    void immediate_submit(std::function<void(VkCommandBuffer cmd)>&& function) const;

    AllocatedBuffer create_buffer(size_t allocSize, VkBufferUsageFlags usage, VmaMemoryUsage memoryUsage) const;
    void destroy_buffer(const AllocatedBuffer& buffer) const;

    GPUMeshBuffers uploadMesh(std::span<const uint32_t> indices, std::span<const Flit::Vertex> vertices) const;

    AllocatedImage create_image(VkExtent3D size, VkFormat format, VkImageUsageFlags usage, bool mipmapped = false);
    AllocatedImage create_image(void* data, VkExtent3D size, VkFormat format, VkImageUsageFlags usage, bool mipmapped = false);
    void destroy_image(const AllocatedImage& img);

private:
	struct MeshResource {
		std::shared_ptr<MeshAsset> mesh;
	};

	struct ModelResource {
		std::shared_ptr<LoadedGLTF> model;
		std::filesystem::path sourcePath;
	};

	struct MaterialResource {
		MaterialInstance material{};

		std::optional<Flit::MaterialDesc> textured;
		VkPipeline pipeline = VK_NULL_HANDLE;
		VkPipelineLayout layout = VK_NULL_HANDLE;
		VkDescriptorSetLayout textureLayout = VK_NULL_HANDLE;
	};

	struct BufferResource {
		AllocatedBuffer buffer{};
		Flit::BufferBindingType type = Flit::BufferBindingType::Storage;
		std::size_t size = 0;
	};

	struct TextureResource {
		AllocatedImage image{};
		VkSampler sampler = VK_NULL_HANDLE;
		Flit::TextureFormat format = Flit::TextureFormat::RGBA8_UNorm;
		uint32_t width = 0;
		uint32_t height = 0;
	};

	struct FullscreenProgramResource {
		VkPipeline pipeline = VK_NULL_HANDLE;
		VkPipelineLayout layout = VK_NULL_HANDLE;
		VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
		std::size_t pushConstantSize = 0;
		std::vector<Flit::FullscreenResourceLayoutBinding> bufferBindings;
	};

	struct FullscreenPassSubmission {
		Flit::FullscreenProgramHandle program;
		std::vector<std::byte> pushConstants;
		std::vector<Flit::FullscreenBufferBinding> bufferBindings;
	};

	struct RenderProgramResource {
		VkPipeline pipeline = VK_NULL_HANDLE;
		VkPipelineLayout layout = VK_NULL_HANDLE;
		VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
		Flit::PrimitiveTopology topology = Flit::PrimitiveTopology::TriangleList;
		std::size_t pushConstantSize = 0;
		uint32_t vertexStride = 0;
		std::vector<Flit::RenderProgramTextureLayoutBinding> textureBindings;
	};

	struct RenderDrawSubmission {
		Flit::RenderProgramHandle program;
		Flit::BufferHandle vertexBuffer;
		uint32_t vertexCount = 0;
		uint32_t firstVertex = 0;
		std::vector<std::byte> pushConstants;
		std::vector<Flit::RenderDrawTextureBinding> textureBindings;
	};

	friend GLTFMetallic_Roughness;

	[[nodiscard]] MeshResource* FindMesh(Flit::MeshHandle handle);
	[[nodiscard]] const MeshResource* FindMesh(Flit::MeshHandle handle) const;

	[[nodiscard]] ModelResource* FindModel(Flit::ModelHandle handle);
	[[nodiscard]] const ModelResource* FindModel(Flit::ModelHandle handle) const;

	[[nodiscard]] MaterialResource* FindMaterial(Flit::MaterialHandle handle);
	[[nodiscard]] const MaterialResource* FindMaterial(Flit::MaterialHandle handle) const;

	[[nodiscard]] BufferResource* FindBuffer(Flit::BufferHandle handle);
	[[nodiscard]] const BufferResource* FindBuffer(Flit::BufferHandle handle) const;

	[[nodiscard]] TextureResource* FindTexture(Flit::TextureHandle handle);
	[[nodiscard]] const TextureResource* FindTexture(Flit::TextureHandle handle) const;

	[[nodiscard]] FullscreenProgramResource* FindFullscreenProgram(Flit::FullscreenProgramHandle handle);
	[[nodiscard]] const FullscreenProgramResource* FindFullscreenProgram(Flit::FullscreenProgramHandle handle) const;

	RenderProgramResource *FindRenderProgram(Flit::RenderProgramHandle handle);
	const RenderProgramResource *FindRenderProgram(Flit::RenderProgramHandle handle) const;

	void BuildDrawContextFromSubmission();
	void draw_fullscreen_passes(VkCommandBuffer cmd);
	void draw_render_programs(VkCommandBuffer cmd);

	void draw_textured(VkCommandBuffer cmd);
	void draw_textured_item(
		VkCommandBuffer cmd,
		const MaterialResource& material,
		const Flit::TextureBinding& binding,
		const glm::mat4& transform,
		const glm::vec4& tint,
		const MeshResource* mesh
	);

	[[nodiscard]] VkShaderModule LoadShaderModuleFromPath(const std::filesystem::path& shaderPath) const;

	[[nodiscard]] VkPipelineLayout CreateGraphicsPipelineLayout(
		std::span<const VkDescriptorSetLayout> descriptorSetLayouts,
		VkShaderStageFlags pushConstantStages,
		std::size_t pushConstantSize
	) const;
	[[nodiscard]] VkPipeline BuildGraphicsPipeline(
		VkShaderModule vertexShader,
		VkShaderModule fragmentShader,
		VkPipelineLayout layout,
		Flit::PrimitiveTopology topology,
		const VkPipelineVertexInputStateCreateInfo& vertexInputInfo,
		bool enableBlending,
		bool enableDepthTest
	) const;
	[[nodiscard]] VkPipelineVertexInputStateCreateInfo BuildVertexInputState(
		const Flit::VertexLayoutDesc& vertexLayout,
		std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
		VkVertexInputBindingDescription& bindingDescription
	) const;

	std::vector<std::optional<MeshResource>> meshResources_;
	std::vector<std::optional<ModelResource>> modelResources_;
	std::vector<std::optional<MaterialResource>> materialResources_;
	std::vector<std::optional<BufferResource>> bufferResources_;
	std::vector<std::optional<TextureResource>> textureResources_;

	std::vector<Flit::RenderItem> submittedOpaque_;
	std::vector<Flit::RenderItem> submittedTransparent_;
	std::vector<Flit::ModelRenderItem> submittedModels_;
	std::vector<Flit::QuadRenderItem> submittedQuads_;

	std::vector<std::optional<FullscreenProgramResource>> fullscreenPrograms_;
	std::vector<std::optional<RenderProgramResource>> renderPrograms_;
	std::vector<FullscreenPassSubmission> submittedFullscreenPasses_;
	std::vector<RenderDrawSubmission> submittedRenderDraws_;

	Flit::RenderView activeView_{};
	Flit::VulkanOverlayCallback overlayCallback_;

	std::vector<std::filesystem::path> shaderRoots_;

    void init_vulkan(bool validation);
    void init_swapchain();
    void init_commands();
    void init_sync_structures();
    void init_descriptors();
    void init_pipelines();
    void init_default_data();

    void create_swapchain(uint32_t width, uint32_t height);
    void resize_swapchain();
    void destroy_swapchain() const;

    SDL_Window* _window = nullptr;
    bool bQuit = false;
};