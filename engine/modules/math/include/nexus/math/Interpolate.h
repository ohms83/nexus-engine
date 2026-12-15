#pragma once

#include <concepts>
#include <functional>

#include <glm/glm.hpp>
#include <glm/gtx/easing.hpp>
#include <glm/gtx/compatibility.hpp>

#include "Math.h"

namespace nxs
{
    namespace Math
    {
        /// Curve applied to normalized interpolation progress.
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

        /**
         * Interpolates between two values over a range using an easing curve.
         *
         * Each interpolation method first normalizes its input with EasingStep(),
         * then applies the selected easing curve. The methods require a compatible
         * GLM overload for the value and factor types.
         *
         * @tparam T0 Value type, such as a floating-point scalar, GLM vector or quaternion.
         * @tparam T1 Floating-point range and progress type; use the same scalar type
         *            as the values for GLM's quaternion and lerp overloads.
         */
        template <typename T0, std::floating_point T1 = float>
        class Interpolator
        {
        public:
            /**
             * @param edge0 Starting value.
             * @param edge1 Ending value.
             * @param range Input at which interpolation reaches the ending value.
             *              Nonpositive values are treated as zero.
             * @param easeMode Curve applied after normalizing progress.
             */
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

            /**
             * Linearly interpolates using glm::lerp. Quaternion results are not
             * necessarily normalized and do not automatically take the shortest path.
             * @param t Position within the input range.
             */
            T0 Lerp(T1 t) const
            {
                return glm::lerp(m_edge0, m_edge1, m_easeFunc(EasingStep(t)));
            }

            /**
             * Spherically interpolates using glm::slerp.
             * For unit quaternions, follows the shortest rotation path; angular
             * speed is constant only when progress is linear in time.
             * @param t Position within the input range.
             */
            T0 Slerp(T1 t) const
            {
                return glm::slerp(m_edge0, m_edge1, m_easeFunc(EasingStep(t)));
            }

            /**
             * Interpolates using glm::mix: linear for scalars and vectors, spherical
             * and oriented for quaternions (not necessarily the shortest path).
             * Use unit quaternions for rotational interpolation.
             * @param t Position within the input range.
             */
            T0 Mix(T1 t) const
            {
                return glm::mix(m_edge0, m_edge1, m_easeFunc(EasingStep(t)));
            }

            /**
             * Returns the uneased progress, clamped to [0, 1]. If the range is
             * approximately zero according to Math::AlmostZero, returns 1.
             * @param t Position within the input range.
             */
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