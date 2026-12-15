#include "nexus/geom/Intersect.h"
#include "nexus/geom/Box.h"
#include "nexus/geom/Sphere.h"
#include "nexus/geom/Ray.h"
#include "nexus/geom/Plane.h"
#include "nexus/geom/Frustum.h"

#include "glm/gtx/intersect.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "tracy/Tracy.hpp"

NXS_NAMESPACE
{
    namespace Geom
    {
        bool IsInside(const glm::vec3& point, const Box& box)
        {
            if (glm::any(glm::lessThan(box.extent, glm::vec3(0.0f)))) return false;
            return glm::all(glm::greaterThanEqual(point, box.GetMin()))
                && glm::all(glm::lessThanEqual(point, box.GetMax()));
        }

        bool IsInside(const glm::vec3& point, const Sphere& sphere)
        {
            if (sphere.radius < 0.0f) return false;
            const auto offset = point - sphere.center;
            return glm::dot(offset, offset) <= sphere.RadiusSquare();
        }

        bool IsInside(const glm::vec3& point, const Frustum& frustum)
        {
            for (const auto& plane : frustum.planes)
            {
                if (glm::dot(plane.normal, point) + plane.distance < 0) return false;
            }

            return true;
        }

        namespace
        {
            void ClearResult(IntersectResult* outResult)
            {
                if (!outResult) return;
                outResult->distance = 0.0f;
                outResult->points.clear();
            }
        }

        bool IsIntersect(const Box& a, const Box& b, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_BoxBox");
            ClearResult(outResult);
            if (glm::any(glm::lessThanEqual(a.extent, glm::vec3(0.0f)))
                || glm::any(glm::lessThanEqual(b.extent, glm::vec3(0.0f))))
            {
                return false;
            }

            const auto offset = b.center - a.center;
            const auto centerDistance = glm::abs(offset);
            const auto combinedExtent = a.extent + b.extent;
            if (!glm::all(glm::lessThanEqual(centerDistance, combinedExtent)))
            {
                return false;
            }

            if (outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                const glm::vec3 penetration = combinedExtent - centerDistance;
                int axis = 0;
                for (int i = 1; i < 3; ++i)
                {
                    if (penetration[i] < penetration[axis]) axis = i;
                }

                glm::vec3 normal(0.0f);
                normal[axis] = offset[axis] >= 0.0f ? 1.0f : -1.0f;

                const glm::vec3 overlapMin = glm::max(a.GetMin(), b.GetMin());
                const glm::vec3 overlapMax = glm::min(a.GetMax(), b.GetMax());
                outResult->distance = penetration[axis];
                outResult->points.push_back({(overlapMin + overlapMax) * 0.5f, normal});
            }

            return true;
        }

        bool IsIntersect(const Box& box, const Sphere& sphere, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_BoxSphere");
            ClearResult(outResult);
            if (sphere.radius < 0.0f || glm::any(glm::lessThan(box.extent, glm::vec3(0.0f))))
            {
                return false;
            }

            const auto closestPoint = glm::clamp(sphere.center, box.GetMin(), box.GetMax());
            const auto offset = sphere.center - closestPoint;
            const float distanceSquared = glm::dot(offset, offset);
            if (distanceSquared > sphere.RadiusSquare())
            {
                return false;
            }

            if (outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                if (distanceSquared > 0.0f)
                {
                    const float distance = std::sqrt(distanceSquared);
                    outResult->distance = sphere.radius - distance;
                    outResult->points.push_back({closestPoint, offset / distance});
                }
                else
                {
                    // Sphere center is inside the box: exit through the nearest face.
                    const glm::vec3 local = sphere.center - box.center;
                    const glm::vec3 faceDistance = box.extent - glm::abs(local);
                    int axis = 0;
                    for (int i = 1; i < 3; ++i)
                    {
                        if (faceDistance[i] < faceDistance[axis]) axis = i;
                    }

                    const float sign = local[axis] >= 0.0f ? 1.0f : -1.0f;
                    glm::vec3 normal(0.0f);
                    normal[axis] = sign;
                    glm::vec3 point = sphere.center;
                    point[axis] = box.center[axis] + sign * box.extent[axis];
                    outResult->distance = sphere.radius + faceDistance[axis];
                    outResult->points.push_back({point, normal});
                }
            }

            return true;
        }

        bool IsIntersect(const Box& box, const Frustum& frustum, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_BoxFrustum");
            ClearResult(outResult);
            if (glm::any(glm::lessThan(box.extent, glm::vec3(0.0f)))) return false;

            const auto min = box.GetMin();
            const auto max = box.GetMax();
            float leastPenetration = std::numeric_limits<float>::infinity();
            glm::vec3 contactPoint(0.0f);
            glm::vec3 contactNormal(0.0f);
            for (const auto& plane : frustum.planes)
            {
                const glm::vec3 positiveVertex(
                    plane.normal.x >= 0.0f ? max.x : min.x,
                    plane.normal.y >= 0.0f ? max.y : min.y,
                    plane.normal.z >= 0.0f ? max.z : min.z);

                const float penetration = glm::dot(plane.normal, positiveVertex) + plane.distance;
                if (penetration < 0.0f)
                {
                    return false;
                }

                if (penetration < leastPenetration)
                {
                    leastPenetration = penetration;
                    contactPoint = positiveVertex;
                    contactNormal = plane.normal;
                }
            }

            if (outResult && std::isfinite(leastPenetration))
            {
                ZoneScopedN("PopulateIntersectionPoints");
                outResult->distance = leastPenetration;
                outResult->points.push_back({contactPoint, contactNormal});
            }

            return true;
        }

        bool IsIntersect(const Sphere& a, const Sphere& b, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_SphereSphere");
            ClearResult(outResult);
            if (a.radius < 0.0f || b.radius < 0.0f) return false;
            const auto combinedRadius = a.radius + b.radius;
            const auto centerOffset = b.center - a.center;
            const float distanceSquared = glm::dot(centerOffset, centerOffset);
            if (distanceSquared > combinedRadius * combinedRadius) return false;

            if (outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                const float distance = std::sqrt(distanceSquared);
                const glm::vec3 normal = distance > std::numeric_limits<float>::epsilon()
                    ? centerOffset / distance
                    : glm::vec3(0.0f, 1.0f, 0.0f);
                const float penetration = combinedRadius - distance;
                outResult->distance = penetration;
                outResult->points.push_back({a.center + normal * (a.radius - penetration * 0.5f), normal});
            }

            return true;
        }

        bool IsIntersect(const Sphere& sphere, const Frustum& frustum, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_SphereFrustum");
            ClearResult(outResult);
            if (sphere.radius <= 0.0f) return false;

            float leastDistance = std::numeric_limits<float>::infinity();
            glm::vec3 contactNormal(0.0f);
            for (const auto& plane : frustum.planes)
            {
                const auto signedDistance = glm::dot(plane.normal, sphere.center) + plane.distance;
                if (signedDistance < -sphere.radius) return false;

                if (signedDistance < leastDistance)
                {
                    leastDistance = signedDistance;
                    contactNormal = plane.normal;
                }
            }

            if (outResult && std::isfinite(leastDistance))
            {
                ZoneScopedN("PopulateIntersectionPoints");
                outResult->distance = sphere.radius + leastDistance;
                outResult->points.push_back({sphere.center - contactNormal * leastDistance, contactNormal});
            }

            return true;
        }

        bool IsIntersect(const Ray& ray, const Sphere& sphere, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_RaySphere");
            if (outResult)
            {
                outResult->distance = 0.0f;
                outResult->points.clear();
            }

            if (sphere.radius <= 0.0f
                || glm::length(ray.direction) <= std::numeric_limits<float>::epsilon())
            {
                return false;
            }

            const glm::vec3 direction = glm::normalize(ray.direction);
            float distance = 0.0f;
            const bool found = glm::intersectRaySphere(
                ray.origin,
                direction,
                sphere.center,
                sphere.RadiusSquare(),
                distance);

            if (found && outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                const glm::vec3 point = ray.origin + direction * distance;
                const glm::vec3 normal = glm::normalize(point - sphere.center);
                outResult->distance = distance;
                outResult->points.push_back({point, normal});
            }

            return found;
        }

        bool IsIntersect(const Ray& ray, const Plane& plane, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_RayPlane");
            if (outResult)
            {
                outResult->distance = 0.0f;
                outResult->points.clear();
            }

            if (glm::length(ray.direction) <= std::numeric_limits<float>::epsilon())
            {
                return false;
            }

            const glm::vec3 direction = glm::normalize(ray.direction);
            float distance = 0.0f;
            const glm::vec3 planePoint = -plane.distance * plane.normal;
            const bool found = glm::intersectRayPlane(
                ray.origin,
                direction,
                planePoint,
                plane.normal,
                distance);

            if (found && outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                outResult->distance = distance;
                outResult->points.push_back({ray.origin + direction * distance, plane.normal});
            }

            return found;
        }

        bool IsIntersect(const Ray& ray, const Box& box, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_RayBox");
            if (outResult)
            {
                outResult->distance = 0.0f;
                outResult->points.clear();
            }

            if (glm::any(glm::lessThan(box.extent, glm::vec3(0.0f))))
            {
                return false;
            }

            const float directionLength = glm::length(ray.direction);
            if (directionLength <= std::numeric_limits<float>::epsilon())
            {
                return false;
            }

            const glm::vec3 direction = ray.direction / directionLength;
            const glm::vec3 min = box.GetMin();
            const glm::vec3 max = box.GetMax();

            float nearDistance = 0.0f;
            float farDistance = std::numeric_limits<float>::infinity();
            int nearAxis = -1;
            int farAxis = -1;

            for (int axis = 0; axis < 3; ++axis)
            {
                if (glm::abs(direction[axis]) <= std::numeric_limits<float>::epsilon())
                {
                    if (ray.origin[axis] < min[axis] || ray.origin[axis] > max[axis])
                    {
                        return false;
                    }
                    continue;
                }

                float firstDistance = (min[axis] - ray.origin[axis]) / direction[axis];
                float secondDistance = (max[axis] - ray.origin[axis]) / direction[axis];
                if (firstDistance > secondDistance)
                {
                    std::swap(firstDistance, secondDistance);
                }

                if (firstDistance > nearDistance)
                {
                    nearDistance = firstDistance;
                    nearAxis = axis;
                }
                if (secondDistance < farDistance)
                {
                    farDistance = secondDistance;
                    farAxis = axis;
                }

                if (nearDistance > farDistance)
                {
                    return false;
                }
            }

            const bool originInside = glm::all(glm::greaterThanEqual(ray.origin, min))
                && glm::all(glm::lessThanEqual(ray.origin, max));

            float distance = 0.0f;
            int axis = -1;
            glm::vec3 normal(0.0f);

            if (originInside)
            {
                distance = farDistance;
                axis = farAxis;
            }
            else
            {
                if (nearDistance < 0.0f)
                {
                    return false;
                }
                distance = nearDistance;
                axis = nearAxis;
            }

            if (distance < 0.0f || axis < 0)
            {
                return false;
            }

            normal[axis] = originInside
                ? (direction[axis] >= 0.0f ? 1.0f : -1.0f)
                : (direction[axis] >= 0.0f ? -1.0f : 1.0f);

            const glm::vec3 point = ray.origin + direction * distance;
            if (outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                outResult->distance = distance;
                outResult->points.push_back({point, normal});
            }

            return true;
        }

        bool IsIntersect(const Box& box, const Ray& ray, IntersectResult* outResult)
        {
            return IsIntersect(ray, box, outResult);
        }

        bool IsIntersect(const Ray& ray, const Frustum& frustum, IntersectResult* outResult)
        {
            ZoneScopedN("IsIntersect_RayFrustum");
            if (outResult)
            {
                outResult->distance = 0.0f;
                outResult->points.clear();
            }

            if (frustum.planes.empty()
                || glm::length(ray.direction) <= std::numeric_limits<float>::epsilon())
            {
                return false;
            }

            const glm::vec3 direction = glm::normalize(ray.direction);
            float nearDistance = 0.0f;
            float farDistance = std::numeric_limits<float>::infinity();
            int nearPlaneIndex = -1;
            int farPlaneIndex = -1;

            for (size_t index = 0; index < frustum.planes.size(); ++index)
            {
                const Plane& plane = frustum.planes[index];
                const float normalLength = glm::length(plane.normal);
                if (normalLength <= std::numeric_limits<float>::epsilon())
                {
                    return false;
                }

                const glm::vec3 normal = plane.normal / normalLength;
                const float signedDistance =
                    glm::dot(normal, ray.origin) + plane.distance / normalLength;
                const float denominator = glm::dot(normal, direction);

                if (glm::abs(denominator) <= std::numeric_limits<float>::epsilon())
                {
                    if (signedDistance < 0.0f)
                    {
                        return false;
                    }
                    continue;
                }

                const float distance = -signedDistance / denominator;
                if (denominator > 0.0f)
                {
                    if (distance > nearDistance)
                    {
                        nearDistance = distance;
                        nearPlaneIndex = static_cast<int>(index);
                    }
                }
                else if (distance < farDistance)
                {
                    farDistance = distance;
                    farPlaneIndex = static_cast<int>(index);
                }

                if (nearDistance > farDistance)
                {
                    return false;
                }
            }

            const bool originInside = IsInside(ray.origin, frustum);
            float distance = 0.0f;
            int planeIndex = -1;

            if (originInside)
            {
                distance = farDistance;
                planeIndex = farPlaneIndex;
            }
            else
            {
                distance = nearDistance;
                planeIndex = nearPlaneIndex;
            }

            if (distance < 0.0f
                || !std::isfinite(distance)
                || planeIndex < 0)
            {
                return false;
            }

            const glm::vec3 normal = glm::normalize(
                frustum.planes[planeIndex].normal);
            const glm::vec3 point = ray.origin + direction * distance;

            if (outResult)
            {
                ZoneScopedN("PopulateIntersectionPoints");
                outResult->distance = distance;
                outResult->points.push_back({point, normal});
            }

            return true;
        }
    }
}