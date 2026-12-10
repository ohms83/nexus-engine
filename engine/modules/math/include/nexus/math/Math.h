#pragma once

#include <concepts>
#include <type_traits>
#include <float.h>
#include <algorithm>

#include "glm/glm.hpp"

#define NXS_INFINITE 0xFFFFFFFF

namespace nxs
{
    namespace Math
    {
        extern const float PI;

        template <typename T>
        inline constexpr bool is_vector = false;
        template <>
        inline constexpr bool is_vector<glm::vec2> = true;
        template <>
        inline constexpr bool is_vector<glm::vec3> = true;
        template <>
        inline constexpr bool is_vector<glm::vec4> = true;

        template <typename T>
        requires std::is_floating_point_v<T>
        T Lerp(T a, T b, float t)
        {
            return a + (b - a) * t;
        }

        template <typename T>
        requires is_vector<T> ||
            std::derived_from<T, glm::vec2> || std::derived_from<T, glm::vec3> ||
            std::derived_from<T, glm::vec4>
        T VLerp(const T& a, const T& b, float t)
        {
            return T (a + (b - a) * t);
        }

        //! Compare whether the two float are approximately equal
        inline bool Approx(float a, float b, float epsilon = FLT_EPSILON)
        {
            return std::abs(a - b) < epsilon;
        }

        //! Compare whether the two double are approximately equal
        inline bool Approx(double a, double b, double epsilon = DBL_EPSILON)
        {
            return std::abs(a - b) < epsilon;
        }

        //! Compare whether the two double are approximately equal
        inline bool AlmostZero(float a, float epsilon = FLT_EPSILON)
        {
            return std::abs(a) < epsilon;
        }

        //! Compare whether the two double are approximately equal
        inline bool AlmostZero(double a, double epsilon = DBL_EPSILON)
        {
            return std::abs(a) < epsilon;
        }

        /**
         * Compare the two floating-points
         * @return 0, if both are approximately equal, 1 if a is greater, or -1 if a is lesser.
         */
        inline int32_t Compare(float a, float b, float epsilon = FLT_EPSILON)
        {
            if (Approx(a, b, epsilon)) return 0;
            else if (a > b) return 1;
            return -1;
        }

        /**
         * Compare the two double precision floating-points
         * @return 0, if both are approximately equal, 1 if a is greater, or -1 if a is lesser.
         */
        inline int32_t Compare(double a, double b, double epsilon = DBL_EPSILON)
        {
            if (Approx(a, b, epsilon)) return 0;
            else if (a > b) return 1;
            return -1;
        }

        inline float Radians(float degrees)
        {
            return glm::radians<float>(degrees);
        }

        inline float Degrees(float radians)
        {
            return glm::degrees<float>(radians);
        }

        inline uint32_t ComputeMaxMipLevel(const int32_t dimension)
        {
            if (dimension <= 1) return 1;

            uint32_t numMips = 1;
            int32_t mipDimension = dimension;
            while (mipDimension > 1)
            {
                mipDimension >>= 1;
                ++numMips;
            }
            return numMips;
        }

        inline uint32_t ComputeMaxMipLevel(const int32_t width, const int32_t height)
        {
            const int32_t maxDimension = std::max(width, height);
            return ComputeMaxMipLevel(maxDimension);
        }
    }
}