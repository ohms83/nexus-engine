#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/container/Array.h"

NXS_NAMESPACE
{
    struct Sphere
    {
        Sphere() = default;
        Sphere(const glm::vec3 pos, float r)
            : center(pos)
            , radius(r)
        {}
        
        float RadiusSquare() const
        {
            return radius * radius;
        }

        /**
         * @brief Return the point on the sphere closest to the reference point p.
         * If p is the sphere center, return the point in the positive X direction.
         */
        glm::vec3 GetClosetPoint(const glm::vec3& p) const
        {
            const glm::vec3 offset = p - center;
            const float distance = glm::length(offset);
            if (distance == 0.0f)
            {
                return center + glm::vec3(radius, 0.0f, 0.0f);
            }

            return center + (offset * (radius / distance));
        }

        /** 
         * @brief Expand box to include point
         */
        void Expand(const glm::vec3& point)
        {
            float dist = glm::distance(center, point);
            if (dist > radius) radius = dist;
        }

        /** 
         * @brief Compute a bounding sphere that covers all the points.
         */
        void Cover(const Array<glm::vec3>& points)
        {
            glm::vec3 minPoint(FLT_MAX);
            glm::vec3 maxPoint(-FLT_MAX);
            for (const auto& point : points)
            {
                minPoint = glm::min(minPoint, point);
                maxPoint = glm::max(maxPoint, point);
            }
            center = (minPoint + maxPoint) * 0.5f;
            radius = glm::length((maxPoint - minPoint) * 0.5f);
        }
        
        glm::vec3 center;
        float radius = 0;
    };
    
}