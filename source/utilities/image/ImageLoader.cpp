//
// Created by willbz on 4/14/26.
//

#include <filesystem>
#include <stdexcept>

#include <stb_image.h>

#include "flit/core/rendering/RenderTypes.h"

namespace Flit {

    ImageData LoadImageRGBA8(const std::filesystem::path& path) {
        int width, height, channels;

        stbi_set_flip_vertically_on_load(true);
        stbi_uc* pixels = stbi_load(path.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);
        if (!pixels) {
            throw std::runtime_error("Failed to load image: " + path.string());
        }

        const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * static_cast<std::size_t>(channels);

        ImageData image{};
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        image.format = TextureFormat::RGBA8_UNorm;
        image.pixels.assign(pixels, pixels + size);

        stbi_image_free(pixels);
        return image;
    }

}
