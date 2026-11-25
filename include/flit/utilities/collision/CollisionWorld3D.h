//
// Created by willbz on 8/31/26.
//
#pragma once

#include "Collision3D.h"

namespace Flit {

    class CollisionWorld3D {
    public:
        [[nodiscard]] ColliderId3D AddStaticTriangleMesh(const TriangleMeshColliderDesc3D& desc);

        bool Remove(ColliderId3D id);

        [[nodiscard]] CapsuleMoveResult3D MoveCapsule(
            const CapsuleCollider3D& capsule,
            const glm::vec3& displacement,
            std::uint32_t maxIterations = 4
        ) const;

        void FindCapsuleOverlaps(
            const CapsuleCollider3D& capsule,
            std::vector<Contact3D>& contacts
        ) const;

        [[nodiscard]] std::size_t ColliderCount() const {
            return activeColliderCount_;
        }

    private:
        struct StaticTriangleMesh {
            std::vector<glm::vec3> vertices;
            std::vector<std::uint32_t> indices;
            Aabb3D bounds;

            CollisionFilter3D filter{};
            std::uintptr_t userData = 0;
        };

        struct ColliderSlot {
            StaticTriangleMesh mesh{};
            std::uint32_t generation = 1;
            bool active = false;
        };

        [[nodiscard]] bool IsValid(ColliderId3D id) const;

        [[nodiscard]] static bool ShouldCollide(
            const CollisionFilter3D& first,
            const CollisionFilter3D& second
        );

        std::vector<ColliderSlot> slots_;
        std::vector<std::uint32_t> freeIndices_;
        std::uint32_t activeColliderCount_ = 0;
    };

}
