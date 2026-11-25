//
// Created by willbz on 8/31/26.
//
#pragma once

#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "glm/vec3.hpp"

namespace Flit {

    using CollisionLayer3D = std::uint32_t;

    struct ColliderId3D {
        std::uint32_t index = std::numeric_limits<std::uint32_t>::max();
        std::uint32_t generation = 0;

        [[nodiscard]] bool IsValid() const {
            return index != std::numeric_limits<std::uint32_t>::max();
        }

        bool operator==(const ColliderId3D&) const = default;
    };

    struct Aabb3D {
        glm::vec3 minimum{0.0f};
        glm::vec3 maximum{0.0f};
    };

    struct CollisionFilter3D {
        CollisionLayer3D layer = 1u;
        CollisionLayer3D mask = std::numeric_limits<CollisionLayer3D>::max();
    };

    struct CapsuleCollider3D {
        glm::vec3 center{0.0f, 1.0f, 0.0f};

        float halfHeight = 0.5f;
        float radius = 0.5f;

        CollisionFilter3D filter;
        std::uintptr_t userData = 0;
    };

    struct TriangleMeshColliderDesc3D {
        std::span<const glm::vec3> vertices;
        std::span<const std::uint32_t> indices;

        CollisionFilter3D filter;
        std::uintptr_t userData = 0;
    };

    struct Contact3D {
        ColliderId3D collider;
        std::uint32_t triangleIndex = std::numeric_limits<std::uint32_t>::max();

        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        glm::vec3 point{0.0f};
        float penetration = 0.0f;
    };

    struct CapsuleMoveResult3D {
        glm::vec3 position{0.0f};
        glm::vec3 appliedDisplacement{0.0f};
        glm::vec3 remainingDisplacement{0.0f};

        bool collided = false;
        bool grounded = false;

        std::vector<Contact3D> contacts;
    };

}
