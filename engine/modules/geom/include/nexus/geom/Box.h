#pragma once

#include "nexus/NxsCommon.h"
#include "nexus/container/Array.h"

NXS_NAMESPACE
{
    struct Box
    {
        Box()
            : center(0.0f)
            , extent(0.0f)
        {}
        explicit Box(const glm::vec3& pos, const glm::vec3& ext)
            : center(pos)
            , extent(ext)
        {}

        glm::vec3 GetMin() const
        {
            return center - extent;
        }

        glm::vec3 GetMax() const
        {
            return center + extent;
        }

        /**
         * @brief Expand box to include another box
         */
        void Union(const Box& b)
        {
            auto min = glm::min(GetMin(), b.GetMin());
            auto max = glm::max(GetMax(), b.GetMax());
            center = (min + max) * 0.5f;
            extent = (max - min) * 0.5f;
        }

        /** 
         * @brief Expand box to include point
         */
        void Expand(const glm::vec3& v)
        {
            auto min = GetMin();
            auto max = GetMax();
            min = glm::min(min, v);
            max = glm::max(max, v);
            center = (min + max) * 0.5f;
            extent = (max - min) * 0.5f;
        }

        /**
         * @brief Intersect with another box
         */
        void Intersect(const Box& b)
        {
            auto min = glm::max(GetMin(), b.GetMin());
            auto max = glm::min(GetMax(), b.GetMax());
            center = (min + max) * 0.5f;
            extent = (max - min) * 0.5f;
        }

        /** 
         * @brief Compute a bounding box that covers all the points.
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
            extent = (maxPoint - minPoint) * 0.5f;
        }

        glm::vec3 center;
        glm::vec3 extent;
    };
}