//
// Created by willbz on 4/14/26.
//
#pragma once

#include <cstdint>
#include <limits>

#include <glm/vec2.hpp>

namespace Flit {

    using CollisionLayer2D = std::uint32_t;

    struct ColliderId2D {
        std::uint32_t index = std::numeric_limits<std::uint32_t>::max();
        std::uint32_t generation = 0;

        [[nodiscard]] bool IsValid() const {
            return index != std::numeric_limits<std::uint32_t>::max();
        }

        bool operator==(const ColliderId2D& other) const = default;
    };

    struct CircleCollider2D {
        glm::vec2 center;
        float radius = 0.5f;

        CollisionLayer2D layer = 1u;
        CollisionLayer2D mask = std::numeric_limits<CollisionLayer2D>::max();

        std::uintptr_t userData = 0;
    };

    struct Contact2D {
        ColliderId2D first{};
        ColliderId2D second{};

        glm::vec2 normal{1.0f, 0.0f};
        glm::vec2 point{0.0f, 0.0f};
        float penetration = 0.0f;
    };

}