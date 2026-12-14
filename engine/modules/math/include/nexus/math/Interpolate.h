#pragma once

#include <glm/glm.hpp>
#include <glm/gtx/easing.hpp>

namespace nxs
{
    namespace Math
    {
        enum class EaseFunc
        {
            Linear,
            Smooth,
            QuadricEaseIn,
            QuadricEaseOut,
            QuadricEaseInOut,
            CubicEaseIn,
            CubicEaseOut,
            CubicEaseInOut,
            QuarticEaseIn,
            QuarticEaseOut,
            QuarticEaseInOut,
            QuinticEaseIn,
            QuinticEaseOut,
            QuinticEaseInOut,
        };

        template <typename T>
        T Lerp(T a, T b, float t)
        {
            return a + (b - a) * t;
        }
    }
}