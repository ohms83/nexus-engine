#pragma once

#include "nexus/NxsCommon.h"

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
        
        glm::vec3 center;
        float radius = 0;
    };
    
}