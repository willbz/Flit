//
// Created by willbz on 3/10/26.
//

#pragma once

#include <filesystem>

#include "flit/core/rendering/RenderTypes.h"

namespace Flit {

    class IRenderer {
    public:
        virtual ~IRenderer() = default;

        virtual MeshHandle CreateMesh(const MeshDesc& desc) = 0;
        virtual void DestroyMesh(MeshHandle mesh) = 0;

        virtual ModelHandle LoadModel(const std::filesystem::path& path) = 0;
        virtual void DestroyModel(ModelHandle model) = 0;
        virtual void SubmitModel(const ModelRenderItem& item) = 0;

        virtual TextureHandle CreateTexture(const TextureDesc& desc) = 0;
        virtual void DestroyTexture(TextureHandle texture) = 0;

        virtual MaterialHandle CreateMaterial(const MaterialDesc& desc) = 0;
        virtual void DestroyMaterial(MaterialHandle material) = 0;
        virtual void SubmitQuad(const QuadRenderItem& item) = 0;

        virtual BufferHandle CreateBuffer(
            BufferBindingType type,
            std::size_t size,
            const void* data
        ) = 0;
        virtual void UpdateBuffer(BufferHandle handle, const void* data, std::size_t size, std::size_t offset) = 0;
        virtual void DestroyBuffer(BufferHandle handle) = 0;

        virtual void SetView(const RenderView& view) = 0;

        virtual void SubmitOpaque(const RenderItem& item) = 0;
        virtual void SubmitTransparent(const RenderItem& item) = 0;

        virtual FullscreenProgramHandle CreateFullscreenProgram(const FullscreenProgramDesc &desc) = 0;
        virtual void DestroyFullscreenProgram(FullscreenProgramHandle handle) = 0;
        virtual void SubmitFullscreenPass(const FullscreenPassDesc &desc) = 0;

        virtual RenderProgramHandle CreateRenderProgram(const RenderProgramDesc& desc) = 0;
        virtual void DestroyRenderProgram(RenderProgramHandle handle) = 0;
        virtual void SubmitDraw(const RenderDrawDesc& desc) = 0;

        virtual void ClearSubmission() = 0;
        virtual void RenderFrame() = 0;
    };
}
