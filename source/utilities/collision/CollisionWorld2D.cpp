//
// Created by willbz on 7/26/26.
//

#include "flit/utilities/collision/CollisionWorld2D.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/geometric.hpp>

#include "flit/utilities/collision/Collision2D.h"

namespace Flit {

    CollisionWorld2D::CollisionWorld2D(const float cellSize)
        : grid_(cellSize) {
    }

    ColliderId2D CollisionWorld2D::AddCircle(const CircleCollider2D& collider) {
        std::uint32_t index;

        if (!freeIndices_.empty()) {
            index = freeIndices_.back();
            freeIndices_.pop_back();
        } else {
            if (slots_.size() >=
                std::numeric_limits<std::uint32_t>::max()) {
                return {};
                }

            index = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        }

        ColliderSlot& slot = slots_[index];
        slot.collider = collider;
        slot.collider.radius = std::max(slot.collider.radius, 0.0f);
        slot.active = true;

        ++activeColliderCount_;

        return ColliderId2D{
            .index = index,
            .generation = slot.generation
        };
    }

    bool CollisionWorld2D::Remove(const ColliderId2D id) {
        if (!IsValid(id)) {
            return false;
        }

        ColliderSlot& slot = slots_[id.index];
        slot.active = false;

        ++slot.generation;

        if (slot.generation == 0) {
            slot.generation = 1;
        }

        freeIndices_.push_back(id.index);
        --activeColliderCount_;

        return true;
    }

    bool CollisionWorld2D::UpdateCircle(
        const ColliderId2D id,
        const CircleCollider2D& collider
    ) {
       if (!IsValid(id)) {
           return false;
       }

       ColliderSlot& slot = slots_[id.index];
       slot.collider = collider;
       slot.collider.radius = std::max(slot.collider.radius, 0.0f);

       return true;
    }

    bool CollisionWorld2D::SetCenter(
        const ColliderId2D id,
        const glm::vec2& center
    ) {
        CircleCollider2D* collider = GetCircle(id);

        if (collider == nullptr) {
            return false;
        }

        collider->center = center;
        return true;
    }

    CircleCollider2D* CollisionWorld2D::GetCircle(
        const ColliderId2D id
    ) {
        if (!IsValid(id)) {
            return nullptr;
        }

        return &slots_[id.index].collider;
    }

    const CircleCollider2D* CollisionWorld2D::GetCircle(
        const ColliderId2D id
    ) const {
        if (!IsValid(id)) {
            return nullptr;
        }

        return &slots_[id.index].collider;
    }

    void CollisionWorld2D::DetectContacts(std::vector<Contact2D> &contacts) {
        contacts.clear();
        grid_.Clear();

        float maximumRadius = 0.0f;

        for (std::size_t i = 0; i < slots_.size(); ++i) {
            const ColliderSlot& slot = slots_[i];

            if (!slot.active) {
                continue;
            }

            grid_.Insert(i, slot.collider.center);
            maximumRadius = std::max(maximumRadius, slot.collider.radius);
        }

        for (std::size_t firstIndex = 0; firstIndex < slots_.size(); ++firstIndex) {
            const ColliderSlot& firstSlot = slots_[firstIndex];

            if (!firstSlot.active) {
                continue;
            }

            const CircleCollider2D& first = firstSlot.collider;
            const float searchRadius = first.radius + maximumRadius;

            const glm::vec2 searchExtent{searchRadius};

            grid_.ForEachInBounds(
                first.center - searchExtent,
                first.center + searchExtent,
                [this,
                 firstIndex,
                 &firstSlot,
                 &contacts](const std::size_t secondIndex) {
                    if (secondIndex <= firstIndex) {
                        return;
                    }

                    const ColliderSlot& secondSlot =
                        slots_[secondIndex];

                    if (!secondSlot.active) {
                        return;
                    }

                    if (!ShouldCollide(
                            firstSlot.collider,
                            secondSlot.collider
                        )) {
                        return;
                    }

                    Contact2D contact{};

                    const ColliderId2D firstId{
                        .index = static_cast<std::uint32_t>(
                            firstIndex
                        ),
                        .generation = firstSlot.generation
                    };

                    const ColliderId2D secondId{
                        .index = static_cast<std::uint32_t>(
                            secondIndex
                        ),
                        .generation = secondSlot.generation
                    };

                    if (FindContact(
                            firstId,
                            firstSlot.collider,
                            secondId,
                            secondSlot.collider,
                            contact
                        )) {
                        contacts.push_back(contact);
                    }
                }
            );
        }
    }

    bool CollisionWorld2D::IsValid(const ColliderId2D id) const {
        if (!id.IsValid() || id.index >= slots_.size()) {
            return false;
        }

        const ColliderSlot& slot = slots_[id.index];

        return slot.active && slot.generation == id.generation;
    }

    bool CollisionWorld2D::ShouldCollide(
        const CircleCollider2D& first,
        const CircleCollider2D& second
    ) {
        const bool firstAcceptsSecond =
            (first.mask & second.layer) != 0u;

        const bool secondAcceptsFirst =
            (second.mask & first.layer) != 0u;

        return firstAcceptsSecond && secondAcceptsFirst;
    }

    bool CollisionWorld2D::FindContact(
        const ColliderId2D firstId,
        const CircleCollider2D& first,
        const ColliderId2D secondId,
        const CircleCollider2D& second,
        Contact2D& contact
    ) {
        constexpr float distanceEpsilonSquared = 0.000001f;

        const glm::vec2 delta = second.center - first.center;
        const float distanceSquared = glm::dot(delta, delta);
        const float minimumDistance =
            first.radius + second.radius;

        if (distanceSquared >=
            minimumDistance * minimumDistance) {
            return false;
            }

        glm::vec2 normal;
        float distance = 0.0f;

        if (distanceSquared > distanceEpsilonSquared) {
            distance = std::sqrt(distanceSquared);
            normal = delta / distance;
        } else {
            normal = (firstId.index ^ secondId.index) & 1u
                ? glm::vec2{1.0f, 0.0f}
            : glm::vec2{0.0f, 1.0f};
        }

        const float penetration =
            minimumDistance - distance;

        contact = Contact2D{
            .first = firstId,
            .second = secondId,
            .normal = normal,
            .point = first.center +
                normal * (first.radius - penetration * 0.5f),
            .penetration = penetration,
        };

        return true;
    }

}
