//
// Created by willbz on 8/31/26.
//
// This is simple and temp implementation of 3D collision, mainly just for the simple collision of the OfficeHorrorGame

#include "../../../include/flit/utilities/collision/CollisionWorld3D.h"

#include "glm/common.hpp"
#include "glm/geometric.hpp"

namespace {

    constexpr float DistanceEpsilonSquared = 0.000001f;
    constexpr float SeparationEpsilon = 0.001f;
    constexpr float GroundNormalThreshold = 0.65f;

    [[nodiscard]] Flit::Aabb3D CalculateBounds(
        const std::vector<glm::vec3>& vertices
    ) {
        if (vertices.empty()) {
            return {};
        }

        Flit::Aabb3D bounds{
            .minimum = vertices.front(),
            .maximum = vertices.front()
        };

        for (const glm::vec3& vertex : vertices) {
            bounds.minimum = glm::min(bounds.minimum, vertex);
            bounds.maximum = glm::max(bounds.maximum, vertex);
        }

        return bounds;
    }

    [[nodiscard]] Flit::Aabb3D CalculateCapsuleBounds(
        const Flit::CapsuleCollider3D& capsule
    ) {
        const glm::vec3 extents{
            capsule.radius,
            capsule.halfHeight + capsule.radius,
            capsule.radius
        };

        return Flit::Aabb3D{
            .minimum = capsule.center - extents,
            .maximum = capsule.center + extents
        };
    }

    [[nodiscard]] bool AabbsOverlap(
        const Flit::Aabb3D& first,
        const Flit::Aabb3D& second
    ) {
        return
            first.minimum.x <= second.maximum.x &&
            first.maximum.x >= second.minimum.x &&
            first.minimum.y <= second.maximum.y &&
            first.maximum.y >= second.minimum.y &&
            first.minimum.z <= second.maximum.z &&
            first.maximum.z >= second.minimum.z;
    }

    [[nodiscard]] glm::vec3 ClosestPointOnTriangle(
        const glm::vec3& point,
        const glm::vec3& a,
        const glm::vec3& b,
        const glm::vec3& c
    ) {
        const glm::vec3 ab = b - a;
        const glm::vec3 ac = c - a;
        const glm::vec3 ap = point - a;

        const float d1 = glm::dot(ab, ap);
        const float d2 = glm::dot(ac, ap);

        if (d1 <= 0.0f && d2 <= 0.0f) {
            return a;
        }

        const glm::vec3 bp = point - b;
        const float d3 = glm::dot(ab, bp);
        const float d4 = glm::dot(ac, bp);

        if (d3 >= 0.0f && d4 >= d3) {
            return b;
        }

        const float vc = d1 * d4 - d3 * d2;

        if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
            const float v = d1 / (d1 + d3);
            return a + v * ab;
        }

        const glm::vec3 cp = point - c;
        const float d5 = glm::dot(ab, cp);
        const float d6 = glm::dot(ac, cp);

        if (d6 >= 0.0f && d5 <= d6) {
            return c;
        }

        const float vb = d5 * d2 - d1 * d6;

        if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
            const float w = d2 / (d2 - d6);
            return a + w * ac;
        }

        const float va = d3 * d6 - d5 * d4;

        if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) {
            const float w = (d4 - d3) / (d4 - d3 + (d5 - d6));
            return b + w * (c - b);
        }

        const float denominator = 1.0f / (va + vb + vc);
        const float v = vb * denominator;
        const float w = vc * denominator;

        return a + ab * v + ac * w;
    }

    [[nodiscard]] glm::vec3 TriangleNormal(
        const glm::vec3& a,
        const glm::vec3& b,
        const glm::vec3& c
    ) {
        const glm::vec3 cross = glm::cross(b - a, c - a);
        const float lengthSquared = glm::dot(cross, cross);

        if (lengthSquared <= DistanceEpsilonSquared) {
            return glm::vec3{0.0f, 1.0f, 0.0f};
        }

        return cross / std::sqrt(lengthSquared);
    }

    [[nodiscard]] unsigned CapsuleSampleCount(const Flit::CapsuleCollider3D& capsule) {
        if (capsule.radius <= 0.0f) {
            return 1;
        }

        const float axisLength = capsule.radius * 2.0f;
        const float spacing = std::max(capsule.radius * 0.75, 0.05);

        return std::max(
            2u,
            static_cast<unsigned>(std::ceil(axisLength / spacing)) + 1u
        );
    }

    [[nodiscard]] glm::vec3 CapsuleSampleCenter(
        const Flit::CapsuleCollider3D& capsule,
        const unsigned index,
        const unsigned sampleCount
    ) {
        if (sampleCount <= 1) {
            return capsule.center;
        }

        const float interpolation = static_cast<float>(index) / static_cast<float>(sampleCount - 1);

        const float y = -capsule.halfHeight + interpolation * capsule.halfHeight * 2.0f;

        return capsule.center + glm::vec3{0.0f, y, 0.0f};
    }

}

namespace Flit {
    ColliderId3D CollisionWorld3D::AddStaticTriangleMesh(const TriangleMeshColliderDesc3D &desc) {
        if (desc.vertices.empty() || desc.indices.size() < 3) {
            return {};
        }

        std::uint32_t index;

        if (!freeIndices_.empty()) {
            index = freeIndices_.back();
            freeIndices_.pop_back();
        } else {
            if (slots_.size() >= std::numeric_limits<std::uint32_t>::max()) {
                return {};
            }

            index = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        }

        ColliderSlot& slot = slots_[index];

        slot.mesh.vertices.assign(
            desc.vertices.begin(),
            desc.vertices.end()
        );

        slot.mesh.indices.clear();
        slot.mesh.indices.reserve(desc.indices.size());

        const std::size_t triangleIndexCount = desc.indices.size() - desc.indices.size() % 3;

        for (std::size_t i = 0; i < triangleIndexCount; i += 3) {
            const std::uint32_t first = desc.indices[i];
            const std::uint32_t second = desc.indices[i + 1];
            const std::uint32_t third = desc.indices[i + 2];

            if (first >= slot.mesh.vertices.size() ||
                second >= slot.mesh.vertices.size() ||
                third >= slot.mesh.vertices.size()) {
                continue;
            }

            slot.mesh.indices.push_back(first);
            slot.mesh.indices.push_back(second);
            slot.mesh.indices.push_back(third);
        }

        if (slot.mesh.indices.empty()) {
            slot.mesh.vertices.clear();
            freeIndices_.push_back(index);
            return {};
        }

        slot.mesh.bounds = CalculateBounds(slot.mesh.vertices);
        slot.mesh.filter = desc.filter;
        slot.mesh.userData = desc.userData;
        slot.active = true;

        ++activeColliderCount_;

        return ColliderId3D {
            .index = index,
            .generation = slot.generation
        };
    }

    bool CollisionWorld3D::Remove(const ColliderId3D id) {
        if (!IsValid(id)) {
            return false;
        }

        ColliderSlot& slot = slots_[id.index];
        slot.active = false;
        slot.mesh = {};

        ++slot.generation;
        if (slot.generation == 0) {
            slot.generation = 1;
        }

        freeIndices_.push_back(id.index);
        --activeColliderCount_;

        return true;
    }

    CapsuleMoveResult3D CollisionWorld3D::MoveCapsule(
        const CapsuleCollider3D& sourceCapsule,
        const glm::vec3 &displacement,
        std::uint32_t maxIterations
    ) const {
        CapsuleMoveResult3D result{};
        result.position = sourceCapsule.center;
        result.remainingDisplacement = displacement;

        CapsuleCollider3D capsule = sourceCapsule;
        capsule.radius = std::max(capsule.radius, 0.001f);
        capsule.halfHeight = std::max(capsule.halfHeight, 0.0f);

        const float movementDistance = glm::length(displacement);
        const float maximumSubstep = std::max(capsule.radius * 0.5f, 0.05f);

        const std::uint32_t substepCount = std::max(
            1u,
            static_cast<std::uint32_t>(std::ceil(movementDistance / maximumSubstep))
        );

        const glm::vec3 substep = displacement / static_cast<float>(substepCount);

        const std::uint32_t iterationCount = std::max(1u, maxIterations);

        for (std::uint32_t step = 0; step < substepCount; ++step) {
            capsule.center += substep;

            for (std::uint32_t iteration = 0; iteration < iterationCount; ++iteration) {
                std::vector<Contact3D> contacts;
                FindCapsuleOverlaps(capsule, contacts);

                if (contacts.empty()) {
                    break;
                }

                result.collided = true;
                bool correctedPosition = false;

                for (const Contact3D& contact : contacts) {
                    if (contact.penetration <= 0.0f) {
                        continue;
                    }

                    capsule.center += contact.normal * (contact.penetration + SeparationEpsilon);

                    result.contacts.push_back(contact);
                    correctedPosition = true;

                    if (contact.normal.y >= GroundNormalThreshold) {
                        result.grounded = true;
                    }
                }

                if (!correctedPosition) {
                    break;
                }
            }
        }

        result.position = capsule.center;
        result.appliedDisplacement = result.position - sourceCapsule.center;
        result.remainingDisplacement = displacement - result.appliedDisplacement;

        return result;
    }

    void CollisionWorld3D::FindCapsuleOverlaps(const CapsuleCollider3D& sourceCapsule, std::vector<Contact3D>& contacts) const {
        contacts.clear();

        CapsuleCollider3D capsule = sourceCapsule;
        capsule.radius = std::max(capsule.radius, 0.001f);
        capsule.halfHeight = std::max(capsule.halfHeight, 0.0f);

        const Aabb3D capsuleBounds = CalculateCapsuleBounds(capsule);

        const unsigned sampleCount = CapsuleSampleCount(capsule);

        for (std::size_t slotIndex = 0; slotIndex < slots_.size(); ++slotIndex) {
            const ColliderSlot& slot = slots_[slotIndex];

            if (!slot.active||
                !ShouldCollide(capsule.filter, slot.mesh.filter) ||
                !AabbsOverlap(capsuleBounds, slot.mesh.bounds)) {
                continue;
            }

            const ColliderId3D colliderId{
                .index = static_cast<std::uint32_t>(slotIndex),
                .generation = slot.generation
            };

            const std::vector<glm::vec3>& vertices = slot.mesh.vertices;
            const std::vector<std::uint32_t>& indices = slot.mesh.indices;

            for (std::size_t indexOffset = 0; indexOffset + 2 < indices.size(); indexOffset += 3) {
                const glm::vec3& a = vertices[indices[indexOffset]];
                const glm::vec3& b = vertices[indices[indexOffset + 1]];
                const glm::vec3& c = vertices[indices[indexOffset + 2]];

                const glm::vec3 triangleNormal = TriangleNormal(a, b, c);

                for (unsigned sampleIndex = 0; sampleIndex < sampleCount; ++sampleIndex) {
                    const glm::vec3 sphereCenter = CapsuleSampleCenter(capsule, sampleIndex, sampleCount);

                    const glm::vec3 closestPoint = ClosestPointOnTriangle(sphereCenter, a, b, c);

                    const glm::vec3 delta = sphereCenter - closestPoint;
                    const float distanceSquared = glm::dot(delta, delta);
                    const float radiusSquared = capsule.radius * capsule.radius;

                    if (distanceSquared >= radiusSquared) {
                        continue;
                    }

                    float distance = 0.0f;
                    glm::vec3 normal{};

                    if (distanceSquared > DistanceEpsilonSquared) {
                        distance = std::sqrt(distanceSquared);
                        normal = delta / distance;
                    } else {
                        normal = triangleNormal;

                        if (glm::dot(normal, sphereCenter - a) < 0.0f) {
                            normal = -normal;
                        }
                    }

                    contacts.push_back(Contact3D{
                        .collider = colliderId,
                        .triangleIndex = static_cast<std::uint32_t>(indexOffset / 3),
                        .normal = normal,
                        .point = closestPoint,
                        .penetration = capsule.radius - distance
                    });
                }
            }
        }
    }

    bool CollisionWorld3D::IsValid(const ColliderId3D id) const {
        if (!id.IsValid() || id.index >= slots_.size()) {
            return false;
        }

        const ColliderSlot& slot = slots_[id.index];

        return slot.active && slot.generation == id.generation;
    }

    bool CollisionWorld3D::ShouldCollide(const CollisionFilter3D &first, const CollisionFilter3D &second) {
        return (first.mask & second.layer) != 0u && (second.mask & first.layer) != 0u;
    }
}
