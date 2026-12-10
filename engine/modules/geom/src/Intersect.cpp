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

        bool IsIntersect(const Box& a, const Box& b)
        {
            if (glm::any(glm::lessThanEqual(a.extent, glm::vec3(0.0f)))
                || glm::any(glm::lessThanEqual(b.extent, glm::vec3(0.0f))))
            {
                return false;
            }

            const auto centerDistance = glm::abs(a.center - b.center);
            const auto combinedExtent = a.extent + b.extent;
            return glm::all(glm::lessThanEqual(centerDistance, combinedExtent));
        }

        bool IsIntersect(const Box& box, const Sphere& sphere)
        {
            if (sphere.radius < 0.0f || glm::any(glm::lessThan(box.extent, glm::vec3(0.0f))))
            {
                return false;
            }

            const auto closestPoint = glm::clamp(sphere.center, box.GetMin(), box.GetMax());
            const auto offset = sphere.center - closestPoint;
            return glm::dot(offset, offset) <= sphere.RadiusSquare();
        }

        bool IsIntersect(const Box& box, const Frustum& frustum)
        {
            if (glm::any(glm::lessThan(box.extent, glm::vec3(0.0f)))) return false;

            const auto min = box.GetMin();
            const auto max = box.GetMax();
            for (const auto& plane : frustum.planes)
            {
                const glm::vec3 positiveVertex(
                    plane.normal.x >= 0.0f ? max.x : min.x,
                    plane.normal.y >= 0.0f ? max.y : min.y,
                    plane.normal.z >= 0.0f ? max.z : min.z);

                if (glm::dot(plane.normal, positiveVertex) + plane.distance < 0.0f)
                {
                    return false;
                }
            }

            return true;
        }

        bool IsIntersect(const Sphere& a, const Sphere& b)
        {
            if (a.radius < 0.0f || b.radius < 0.0f) return false;
            const auto combinedRadius = a.radius + b.radius;
            const auto centerOffset = a.center - b.center;
            return glm::dot(centerOffset, centerOffset) <= combinedRadius * combinedRadius;
        }

        bool IsIntersect(const Sphere& sphere, const Frustum& frustum)
        {
            if (sphere.radius <= 0.0f) return false;

            for (const auto& plane : frustum.planes)
            {
                const auto signedDistance = glm::dot(plane.normal, sphere.center) + plane.distance;
                if (signedDistance < -sphere.radius) return false;
            }

            return true;
        }

        bool IsIntersect(const Ray& ray, const Sphere& sphere, IntersectResult* outResult)
        {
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
                const glm::vec3 point = ray.origin + direction * distance;
                const glm::vec3 normal = glm::normalize(point - sphere.center);
                outResult->distance = distance;
                outResult->points.push_back({point, normal});
            }

            return found;
        }

        bool IsIntersect(const Ray& ray, const Plane& plane, IntersectResult* outResult)
        {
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
                outResult->distance = distance;
                outResult->points.push_back({ray.origin + direction * distance, plane.normal});
            }

            return found;
        }

        bool IsIntersect(const Ray& ray, const Box& box, IntersectResult* outResult)
        {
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
                outResult->distance = distance;
                outResult->points.push_back({point, normal});
            }

            return true;
        }
    }
}