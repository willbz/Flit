//
// Created by willbz on 11/24/26.
//
#pragma once

#include <cstdint>
#include <span>

#include "mesh.vert.h"
#include "mesh.frag.h"
#include "fullscreen.vert.h"
#include "textured.vert.h"
#include "textured.frag.h"

namespace Flit::Vulkan::Detail {

    inline constexpr std::span<const std::uint32_t> TexturedVertexShader{
        flit_textured_vert_spirv
    };

    inline constexpr std::span<const std::uint32_t> TexturedFragmentShader{
        flit_textured_frag_spirv
    };

    inline constexpr std::span<const std::uint32_t> MeshVertexShader{
        flit_mesh_vert_spirv
    };

    inline constexpr std::span<const std::uint32_t> MeshFragmentShader{
        flit_mesh_frag_spirv
    };

    inline constexpr std::span<const std::uint32_t> FullscreenVertexShader{
        flit_fullscreen_vert_spirv
    };

}