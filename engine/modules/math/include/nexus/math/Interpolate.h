#pragma once

#include <concepts>
#include <functional>

#include <glm/glm.hpp>
#include <glm/gtx/easing.hpp>
#include "Math.h"

namespace nxs
{
    namespace Math
    {
        enum class EasingMode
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

        template <typename T0, std::floating_point T1 = float>
        class Interpolator
        {
        public:
            explicit Interpolator(T0 edge0, T0 edge1, T1 range, EasingMode easeMode = EasingMode::Linear)
                : m_edge0(edge0)
                , m_edge1(edge1)
                , m_range(range <= 0 ? 0 : range)
            {
                switch(easeMode)
                {
                case Math::EasingMode::Linear:
                    m_easeFunc = [](T1 step) {
                        return glm::linearInterpolation(step);
                    };
                    break;
                case Math::EasingMode::Smooth:
                    m_easeFunc = [](T1 step) {
                        return glm::smoothstep(T1(0), T1(1), step);
                    };
                    break;
                case Math::EasingMode::QuadricEaseIn:
                    m_easeFunc = [](T1 step) {
                        return glm::quadraticEaseIn(step);
                    };
                    break;
                case Math::EasingMode::QuadricEaseOut:
                    m_easeFunc = [](T1 step) {
                        return glm::quadraticEaseOut(step);
                    };
                    break;
                case Math::EasingMode::QuadricEaseInOut:
                    m_easeFunc = [](T1 step) {
                        return glm::quadraticEaseInOut(step);
                    };
                    break;
                case Math::EasingMode::CubicEaseIn:
                    m_easeFunc = [](T1 step) {
                        return glm::cubicEaseIn(step);
                    };
                    break;
                case Math::EasingMode::CubicEaseOut:
                    m_easeFunc = [](T1 step) {
                        return glm::cubicEaseOut(step);
                    };
                    break;
                case Math::EasingMode::CubicEaseInOut:
                    m_easeFunc = [](T1 step) {
                        return glm::cubicEaseInOut(step);
                    };
                    break;
                case Math::EasingMode::QuarticEaseIn:
                    m_easeFunc = [](T1 step) {
                        return glm::quarticEaseIn(step);
                    };
                    break;
                case Math::EasingMode::QuarticEaseOut:
                    m_easeFunc = [](T1 step) {
                        return glm::quarticEaseOut(step);
                    };
                    break;
                case Math::EasingMode::QuarticEaseInOut:
                    m_easeFunc = [](T1 step) {
                        return glm::quarticEaseInOut(step);
                    };
                    break;
                case Math::EasingMode::QuinticEaseIn:
                    m_easeFunc = [](T1 step) {
                        return glm::quinticEaseIn(step);
                    };
                    break;
                case Math::EasingMode::QuinticEaseOut:
                    m_easeFunc = [](T1 step) {
                        return glm::quinticEaseOut(step);
                    };
                    break;
                case Math::EasingMode::QuinticEaseInOut:
                    m_easeFunc = [](T1 step) {
                        return glm::quinticEaseInOut(step);
                    };
                    break;
                default:
                    break;
                }
            }

            T0 Lerp(T1 t) const
            {
                return glm::mix(m_edge0, m_edge1, m_easeFunc(EasingStep(t)));
            }

            T1 EasingStep(T1 t) const
            {
                return Math::AlmostZero(m_range) ? 1 : glm::clamp<T1>(t / m_range, T1(0), T1(1));
            }
        private:
            using EaseFunc = std::function<T1(T1)>;
            T0 m_edge0{};
            T0 m_edge1{};
            T1 m_range{};
            EaseFunc m_easeFunc = [](T1 step) { return step; };
        };
    }
}