#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/container/Array.h"

NXS_NAMESPACE
{
    struct Box;
    struct Sphere;
    struct Plane;
    struct Ray;
    struct Frustum;

    namespace Geom
    {
        /**
         * @brief One point where a ray intersects a shape.
         */
        struct IntersectPoint
        {
            /// World-space intersection point.
            glm::vec3 point;
            /// Unit surface normal at the intersection point.
            glm::vec3 normal;
        };

        /**
         * @brief Details for the nearest valid ray intersection.
         *
         * `distance` is measured from the ray origin along the normalized ray
         * direction. `points` contains the reported intersection; shape
         * functions may add more entries in the future.
         */
        struct IntersectResult
        {
            /// Distance along the normalized ray direction.
            float distance = 0;
            /// Intersection points and surface normals.
            Array<IntersectPoint> points;
        };

        /// Tests whether a point is inside an axis-aligned box.
        NODISCARD extern bool IsInside(const glm::vec3& point, const Box& box);
        /// Tests whether a point is inside or on a sphere.
        NODISCARD extern bool IsInside(const glm::vec3& point, const Sphere& sphere);
        /// Tests whether a point is inside all frustum half-spaces.
        NODISCARD extern bool IsInside(const glm::vec3& point, const Frustum& frustum);

        /**
         * Shape/shape overlap tests optionally report a contact in `outResult`
         * (cleared on every call): `distance` is the penetration depth, and
         * `points` holds one contact point with a unit normal. The normal points
         * from the first shape toward the second; for frustum overloads it is the
         * inward normal of the least-penetrated plane.
         */

        /// Tests whether two axis-aligned boxes overlap.
        NODISCARD extern bool IsIntersect(const Box& a, const Box& b, IntersectResult* outResult = nullptr);
        /// Tests whether an axis-aligned box overlaps a sphere.
        NODISCARD extern bool IsIntersect(const Box& box, const Sphere& sphere, IntersectResult* outResult = nullptr);
        /// Tests whether an axis-aligned box overlaps a frustum.
        NODISCARD extern bool IsIntersect(const Box& box, const Frustum& frustum, IntersectResult* outResult = nullptr);
        /// Tests whether two spheres overlap.
        NODISCARD extern bool IsIntersect(const Sphere& a, const Sphere& b, IntersectResult* outResult = nullptr);
        /// Tests whether a sphere overlaps a frustum.
        NODISCARD extern bool IsIntersect(const Sphere& sphere, const Frustum& frustum, IntersectResult* outResult = nullptr);

        /**
         * @brief Finds a ray/sphere intersection.
         *
         * Returns the nearest intersection at a non-negative distance. If the
         * ray starts inside the sphere, the exit point is returned.
         * `ray.direction` is normalized internally.
         */
        NODISCARD extern bool IsIntersect(const Ray& ray, const Sphere& sphere, IntersectResult* outResult = nullptr);
        /**
         * @brief Finds a ray/plane intersection.
         *
         * Returns no intersection for parallel rays or intersections behind
         * the ray origin. `ray.direction` is normalized internally.
         */
        NODISCARD extern bool IsIntersect(const Ray& ray, const Plane& plane, IntersectResult* outResult = nullptr);
        /**
         * @brief Finds a ray/axis-aligned-box intersection.
         *
         * Returns the nearest entry point outside the box or the exit point
         * when the ray starts inside. `ray.direction` is normalized internally.
         */
        NODISCARD extern bool IsIntersect(const Ray& ray, const Box& box, IntersectResult* outResult = nullptr);
        /// Symmetric box/ray intersection overload.
        NODISCARD extern bool IsIntersect(const Box& box, const Ray& ray, IntersectResult* outResult = nullptr);
        /**
         * @brief Finds a ray/frustum intersection.
         *
         * The frustum is treated as the convex intersection of its six plane
         * half-spaces. Returns the nearest entry point outside the frustum or
         * the exit point when the ray starts inside. `ray.direction` is
         * normalized internally.
         *
         * @param ray Ray to test.
         * @param frustum Convex frustum to test against.
         * @param outResult Optional details to populate on success.
         * @return True if the ray has a valid forward intersection.
         */
        NODISCARD extern bool IsIntersect(const Ray& ray, const Frustum& frustum, IntersectResult* outResult = nullptr);
    }
}