//
// Created by willbz on 4/14/26.
//

#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <glm/vec2.hpp>

namespace Flit {

    struct UniformGridCoord {
        int x = 0;
        int y = 0;

        bool operator==(const UniformGridCoord& other) const = default;
    };

    struct UniformGridCoordHasher {
        std::size_t operator()(const UniformGridCoord& coord) const noexcept {
            const auto x = static_cast<std::uint64_t>(
                static_cast<std::uint32_t>(coord.x)
            );
            const auto y = static_cast<std::uint64_t>(
                static_cast<std::uint32_t>(coord.y)
            );

            return x << 32u ^ y;
        }
    };

    class UniformGrid2D {
    public:
        explicit UniformGrid2D(float cellSize)
            : cellSize_(cellSize > 0.0f ? cellSize : 1.0f) {
        }

        void Clear() {
            cells_.clear();
        }

        [[nodiscard]] float CellSize() const {
            return cellSize_;
        }

        [[nodiscard]] UniformGridCoord ToCoord(const glm::vec2& position) const {
            return UniformGridCoord{
                .x = static_cast<int>(std::floor(position.x / cellSize_)),
                .y = static_cast<int>(std::floor(position.y / cellSize_)),
            };
        }

        void Insert(std::size_t id, const glm::vec2& position) {
            cells_[ToCoord(position)].push_back(id);
        }

        template<typename Fn>
        void ForEachNearby(
            const glm::vec2& position,
            Fn&& fn
        ) const {
            const UniformGridCoord base = ToCoord(position);

            ForEachInCellRange(
                UniformGridCoord{base.x - 1, base.y - 1},
                UniformGridCoord{base.x + 1, base.y + 1},
                std::forward<Fn>(fn)
            );
        }

        template<typename Fn>
        void ForEachInBounds(
            const glm::vec2& minimum,
            const glm::vec2& maximum,
            Fn&& fn
        ) const {
            const glm::vec2 orderedMinimum{
                std::min(minimum.x, maximum.x),
                std::min(minimum.y, maximum.y)
            };

            const glm::vec2 orderedMaximum{
                std::max(minimum.x, maximum.x),
                std::max(minimum.y, maximum.y)
            };

            ForEachInCellRange(
                ToCoord(orderedMinimum),
                ToCoord(orderedMaximum),
                std::forward<Fn>(fn)
            );
        }

    private:
        template<typename Fn>
        void ForEachInCellRange(
            const UniformGridCoord& minimum,
            const UniformGridCoord& maximum,
            Fn&& fn
        ) const {
            for (int y = minimum.y; y <= maximum.y; ++y) {
                for (int x = minimum.x; x <= maximum.x; ++x) {
                    const auto it = cells_.find(
                        UniformGridCoord{x, y}
                    );

                    if (it == cells_.end()) {
                        continue;
                    }

                    for (const std::size_t id : it->second) {
                        fn(id);
                    }
                }
            }
        }

        float cellSize_ = 1.0f;

        std::unordered_map<
            UniformGridCoord,
            std::vector<std::size_t>,
            UniformGridCoordHasher
        > cells_;
    };
}
