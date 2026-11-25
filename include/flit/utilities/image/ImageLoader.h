//
// Created by willbz on 4/14/26.
//
#pragma once

#include <filesystem>

#include "../../core/rendering/RenderTypes.h"

namespace Flit {

    ImageData LoadImageRGBA8(const std::filesystem::path& path);

}
