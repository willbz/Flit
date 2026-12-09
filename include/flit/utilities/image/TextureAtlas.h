//
// Created by willbz on 11/25/26.
//
#pragma once

#include <cmath>
#include <cstdint>
#include <stdexcept>

#include "flit/core/rendering/RenderTypes.h"

namespace Flit {

    struct AtlasRect {
        std::uint32_t x = 0;
        std::uint32_t y = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
    };

    struct TextureRegion {
        TextureHandle texture{};
        glm::vec2 uvMin{0.0f};
        glm::vec2 uvMax{1.0f};
        glm::uvec2 pixelSize{0u};

        [[nodiscard]] TextureBinding Binding(
            bool flipX = false,
            bool flipY = false
        ) const {
            return TextureBinding{
                .texture = texture,
                .uvOffset = uvMin,
                .uvScale = uvMax - uvMin
            }.Flipped(flipX, flipY);
        }

        [[nodiscard]] glm::vec2 MapUV(glm::vec2 localUV, const bool flipX = false, const bool flipY = false) const {
            const auto binding = Binding(flipX, flipY);
            return binding.uvOffset + localUV * binding.uvScale;
        }
    };

    class TextureAtlas {
    public:
        TextureAtlas(
            TextureHandle texture,
            std::uint32_t width,
            std::uint32_t height
        ) : texture_(texture), width_(width), height_(height) {
            if (!texture.IsValid() || width == 0 || height == 0) {
                throw std::invalid_argument(
                    "TextureAtlas requires a valid texture and non-zero dimensions"
                );
            }
        }

        [[nodiscard]] TextureRegion Region(AtlasRect rect, float insetPixels = 0.0f) const {
            if (rect.width == 0 || rect.height == 0 || rect.x >= width_ ||
                rect.y >= height_ || rect.width > width_ - rect.x ||
                rect.height > height_ - rect.y
            ) {
                throw std::out_of_range("Atlas region outside the texture");
            }

            if (!std::isfinite(insetPixels) || insetPixels < 0.0f ||
                insetPixels > static_cast<float>(rect.width) * 0.5f ||
                insetPixels > static_cast<float>(rect.height) * 0.5f
            ) {
                throw std::invalid_argument("Invalid atlas UV inset");
            }

            const glm::vec2 textureSize{
                static_cast<float>(width_),
                static_cast<float>(height_)
            };

            const glm::vec2 begin{
                static_cast<float>(rect.x),
                static_cast<float>(rect.y)
            };

            const glm::vec2 end = begin + glm::vec2{
                static_cast<float>(rect.width),
                static_cast<float>(rect.height)
            };

            return TextureRegion{
                .texture = texture_,
                .uvMin = (begin + glm::vec2{insetPixels}) / textureSize,
                .uvMax = (end - glm::vec2{insetPixels}) / textureSize,
                .pixelSize = glm::uvec2{rect.width, rect.height}
            };
        }

        [[nodiscard]] TextureRegion Cell(
            std::uint32_t column,
            std::uint32_t row,
            std::uint32_t cellWidth,
            std::uint32_t cellHeight,
            std::uint32_t spacing = 0,
            std::uint32_t margin = 0,
            float insetPixels = 0.0f
        ) const {
            if (cellWidth == 0 || cellHeight == 0 ||
                margin > width_ / 2 || margin > height_ / 2
            ) {
                throw std::invalid_argument("Invalid atlas grid dimensions");
            }

            const std::uint64_t availableWidth = width_ - 2u * margin;
            const std::uint64_t availableHeight = height_ - 2u * margin;
            const std::uint64_t stepX = static_cast<std::uint64_t>(cellWidth) + spacing;
            const std::uint64_t stepY = static_cast<std::uint64_t>(cellHeight) + spacing;

            if (cellWidth > availableWidth || cellHeight > availableHeight ||
                column > (availableWidth - cellWidth) / stepX || row > (availableHeight - cellHeight) / stepY
            ) {
                throw std::out_of_range("Atlas cell outside the grid");
            }

            return Region(
                AtlasRect{
                    .x = static_cast<std::uint32_t>(margin + column * stepX),
                    .y = static_cast<std::uint32_t>(margin + row * stepY),
                    .width = cellWidth,
                    .height = cellHeight
                }, insetPixels
            );
        }

    private:
        TextureHandle texture_;
        std::uint32_t width_;
        std::uint32_t height_;
    };

}
