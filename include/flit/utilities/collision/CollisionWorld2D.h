//
// Created by willbz on 7/26/26.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Collision2D.h"
#include "flit/utilities/spatial/UniformGrid2D.h"

namespace Flit {

    class CollisionWorld2D {
    public:
        explicit CollisionWorld2D(float cellSize = 1.0f);

        [[nodiscard]] ColliderId2D AddCircle(const CircleCollider2D& collider);

        bool Remove(ColliderId2D id);

        bool UpdateCircle(ColliderId2D id, const CircleCollider2D& collider);

        bool SetCenter(ColliderId2D id, const glm::vec2& center);

        [[nodiscard]] CircleCollider2D* GetCircle(ColliderId2D id);
        [[nodiscard]] const CircleCollider2D* GetCircle(
            ColliderId2D id
        ) const;

        void DetectContacts(std::vector<Contact2D>& contacts);

        [[nodiscard]] std::size_t ColliderCount() const {
            return activeColliderCount_;
        }

    private:
        struct ColliderSlot {
            CircleCollider2D collider{};
            std::uint32_t generation = 1;
            bool active = false;
        };

        [[nodiscard]] bool IsValid(ColliderId2D id) const;

        [[nodiscard]] static bool ShouldCollide(
            const CircleCollider2D& first,
            const CircleCollider2D& second
        );

        [[nodiscard]] static bool FindContact(
            ColliderId2D firstId,
            const CircleCollider2D& first,
            ColliderId2D secondId,
            const CircleCollider2D& second,
            Contact2D& contact
        );

        UniformGrid2D grid_;
        std::vector<ColliderSlot> slots_;
        std::vector<std::uint32_t> freeIndices_;
        std::size_t activeColliderCount_ = 0;
    };

}
