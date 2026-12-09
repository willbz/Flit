//
// Created by willbz on 3/10/26.
//

#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include <filesystem>
#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace Flit {

    // Geometry -----------------------------------------------------

    struct Vertex {
        glm::vec3 position;
        float uv_x;
        glm::vec3 normal;
        float uv_y;
        glm::vec4 color;
    };

    enum class PrimitiveTopology {
        TriangleList,
        LineList,
        LineStrip
    };

    // GPU Handles --------------------------------------------------

    struct MeshHandle {
        uint32_t id = 0;

        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct MaterialHandle {
        uint32_t id = 0;

        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct BufferHandle {
        uint32_t id = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct TextureHandle {
        uint32_t id = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct FullscreenProgramHandle {
        uint32_t id = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct RenderProgramHandle {
        uint32_t id = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct ModelHandle {
        uint32_t id = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    // Mesh / Resource Descriptions ---------------------------------

    struct MeshDesc {
        std::span<const Vertex> vertices;
        std::span<const uint32_t> indices;
        PrimitiveTopology topology = PrimitiveTopology::TriangleList;
    };

    enum class TextureFormat {
        RGBA8_UNorm
    };

    struct TextureDesc {
        uint32_t width = 0;
        uint32_t height = 0;
        TextureFormat format = TextureFormat::RGBA8_UNorm;
        const void* data = nullptr;
        std::size_t size = 0;
    };

    struct TextureBinding {
        TextureHandle texture{};
        glm::vec2 uvOffset{0.0f};
        glm::vec2 uvScale{1.0f};

        [[nodiscard]] TextureBinding Flipped(bool horizontal, bool vertical) const {
            auto result = *this;
            if (horizontal) {
                result.uvOffset.x += result.uvScale.x;
                result.uvScale.x = -result.uvScale.x;
            }
            if (vertical) {
                result.uvOffset.y += result.uvScale.y;
                result.uvScale.y = -result.uvScale.y;
            }
            return result;
        }
    };

    enum class BlendMode {
        Opaque,
        Alpha,
        Additive
    };

    enum class TextureFilter {
        Nearest,
        Linear
    };

    struct MaterialDesc {
        TextureBinding baseColor{};
        glm::vec4 tint{1.0f};
        BlendMode blendMode = BlendMode::Alpha;
        TextureFilter filter = TextureFilter::Nearest;
        bool depthTest = false;
        bool depthWrite = false;
    };

    struct QuadRenderItem {
        MaterialHandle material{};
        glm::mat4 transform{1.0f};
        glm::vec2 size{1.0f};
        glm::vec2 pivot{0.5f};
        glm::vec4 tint{1.0f};
        std::optional<TextureBinding> baseColorOverride{};
    };

    // Scene / View State -------------------------------------------

    struct RenderView {
        glm::mat4 view{1.0f};
        glm::mat4 proj{1.0f};
        glm::vec4 ambientColor{0.1f, 0.1f, 0.1f, 1.0f};
        glm::vec4 sunlightDirection{0.0f, 1.0f, 0.5f, 0.0f};
        glm::vec4 sunlightColor{1.0f, 1.0f, 1.0f, 1.0f};
    };

    struct viewport2D {
        glm::vec2 center{0.0f, 0.0f};
        float zoom = 1.0f;
        float aspectRatio = 1.0f;
    };

    struct RenderItem {
        MeshHandle mesh;
        MaterialHandle material;
        glm::mat4 transform{1.0f};
        std::optional<TextureBinding> baseColorOverride{};
    };

    struct ModelRenderItem {
        ModelHandle model;
        glm::mat4 transform{1.0f};
    };


    // Vertex Layout ------------------------------------------------

    enum class VertexAttributeFormat {
        Float1,
        Float2,
        Float3,
        Float4
    };

    struct VertexAttributeDesc {
        uint32_t location = 0;
        VertexAttributeFormat format = VertexAttributeFormat::Float3;
        uint32_t offset = 0;
    };

    struct VertexLayoutDesc {
        uint32_t stride = 0;
        std::span<const VertexAttributeDesc> attributes{};
    };

    // Render Pipeline ----------------------------------------------

    struct RenderProgramTextureLayoutBinding {
        uint32_t binding = 0;
    };

    struct RenderProgramDesc {
        std::filesystem::path vertexShaderPath;
        std::filesystem::path fragmentShaderPath;
        PrimitiveTopology topology = PrimitiveTopology::TriangleList;
        VertexLayoutDesc vertexLayout{};
        std::size_t pushConstantSize = 0;
        bool enableBlending = false;
        bool enableDepthTest = false;
        std::span<const RenderProgramTextureLayoutBinding> textureBindings{};
    };

    // Render Commands ----------------------------------------------

    struct RenderDrawTextureBinding {
        uint32_t binding = 0;
        TextureHandle texture;
    };

    struct RenderDrawDesc {
        RenderProgramHandle program;
        BufferHandle vertexBuffer;
        uint32_t vertexCount = 0;
        uint32_t firstVertex = 0;
        const void* pushConstants = nullptr;
        std::size_t pushConstantSize = 0;
        std::span<const RenderDrawTextureBinding> textureBindings{};
    };

    // Shader Metadata ----------------------------------------------

    enum class ShaderStageType {
        Vertex,
        Fragment,
        Compute
    };

    // Fullscreen Rendering -----------------------------------------

    enum class BufferBindingType {
        Vertex,
        Storage,
        Uniform
    };

    struct FullscreenResourceLayoutBinding {
        uint32_t binding = 0;
        BufferBindingType type = BufferBindingType::Storage;
    };

    struct FullscreenBufferBinding {
        uint32_t binding = 0;
        BufferHandle buffer;
    };

    struct FullscreenProgramDesc {
        std::filesystem::path fragmentShaderPath;
        std::size_t pushConstantSize = 0;
        std::span<const FullscreenResourceLayoutBinding> bufferBindings{};
    };

    struct FullscreenPassDesc {
        FullscreenProgramHandle program;
        const void* pushConstants = nullptr;
        std::size_t pushConstantSize = 0;
        std::span<const FullscreenBufferBinding> bufferBindings{};
    };

    struct FullscreenPassDraw {
        FullscreenProgramHandle program;
        const void* pushConstants = nullptr;
        std::size_t pushConstantSize = 0;
    };

    // Image data ---------------------------------------------------

    struct ImageData {
        uint32_t width = 0;
        uint32_t height = 0;
        TextureFormat format = TextureFormat::RGBA8_UNorm;
        std::vector<std::uint8_t> pixels;
    };
}