#include <cmath>
#include <limits>

#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/math/Interpolate.h"

USING_NAMESPACE_NXS;

TEST(MathTest, ComputeMaxMipLevel)
{
    EXPECT_EQ(Math::ComputeMaxMipLevel(1), 1);
    EXPECT_EQ(Math::ComputeMaxMipLevel(128), 8);
    EXPECT_EQ(Math::ComputeMaxMipLevel(1920), 11);
    EXPECT_EQ(Math::ComputeMaxMipLevel(1920, 1080), 11);
    EXPECT_EQ(Math::ComputeMaxMipLevel(1920, 1921), 11);
}

TEST(MathTest, InterpolatorClampsAndInterpolatesVectors)
{
    const Math::Interpolator<glm::vec3> interpolator(
        glm::vec3(0.f),
        glm::vec3(10.f),
        2.f);

    const auto midpoint = interpolator.Lerp(1.f);
    EXPECT_FLOAT_EQ(midpoint.x, 5.f);
    EXPECT_FLOAT_EQ(midpoint.y, 5.f);
    EXPECT_FLOAT_EQ(midpoint.z, 5.f);
    EXPECT_FLOAT_EQ(interpolator.Lerp(3.f).x, 10.f);
}

TEST(MathTest, InterpolatorAppliesSmoothEasing)
{
    const Math::Interpolator<float> interpolator(
        0.f,
        4.f,
        2.f,
        Math::EasingMode::Smooth);

    EXPECT_FLOAT_EQ(interpolator.Lerp(1.f), 2.0f);
    EXPECT_FLOAT_EQ(interpolator.Lerp(0.f), 0.f);
    EXPECT_FLOAT_EQ(interpolator.Lerp(2.f), 4.f);
}

TEST(MathTest, InterpolatorAppliesEasingModes)
{
    struct Case
    {
        Math::EasingMode mode;
        float expected;
        float expectedLate;
    };
    const Case cases[] = {
        {Math::EasingMode::Linear, 0.25f, 0.75f},
        {Math::EasingMode::Smooth, 0.15625f, 0.84375f},
        {Math::EasingMode::QuadricEaseIn, 0.0625f, 0.5625f},
        {Math::EasingMode::QuadricEaseOut, 0.4375f, 0.9375f},
        {Math::EasingMode::QuadricEaseInOut, 0.125f, 0.875f},
        {Math::EasingMode::CubicEaseIn, 0.015625f, 0.421875f},
        {Math::EasingMode::CubicEaseOut, 0.578125f, 0.984375f},
        {Math::EasingMode::CubicEaseInOut, 0.0625f, 0.9375f},
        {Math::EasingMode::QuarticEaseIn, 0.00390625f, 0.31640625f},
        {Math::EasingMode::QuarticEaseOut, 0.68359375f, 0.99609375f},
        {Math::EasingMode::QuarticEaseInOut, 0.03125f, 0.96875f},
        {Math::EasingMode::QuinticEaseIn, 0.0009765625f, 0.2373046875f},
        {Math::EasingMode::QuinticEaseOut, 0.7626953125f, 0.9990234375f},
        {Math::EasingMode::QuinticEaseInOut, 0.015625f, 0.984375f},
    };

    for (const auto& test : cases)
    {
        SCOPED_TRACE(static_cast<int>(test.mode));
        const Math::Interpolator<float> interpolator(0.f, 1.f, 2.f, test.mode);
        EXPECT_FLOAT_EQ(interpolator.Lerp(0.f), 0.f);
        EXPECT_FLOAT_EQ(interpolator.Lerp(0.5f), test.expected);
        EXPECT_FLOAT_EQ(interpolator.Lerp(1.5f), test.expectedLate);
        EXPECT_FLOAT_EQ(interpolator.Lerp(2.f), 1.f);
    }
}

TEST(MathTest, InterpolatorNormalizesAndClampsProgress)
{
    const Math::Interpolator<double, double> interpolator(10.0, 20.0, 2.0, Math::EasingMode::CubicEaseIn);
    EXPECT_DOUBLE_EQ(interpolator.EasingStep(-1.0), 0.0);
    EXPECT_DOUBLE_EQ(interpolator.EasingStep(0.5), 0.25);
    EXPECT_DOUBLE_EQ(interpolator.EasingStep(3.0), 1.0);
    EXPECT_DOUBLE_EQ(interpolator.Mix(-1.0), 10.0);
    EXPECT_DOUBLE_EQ(interpolator.Mix(3.0), 20.0);

    for (const float range : {0.f, -1.f, std::numeric_limits<float>::epsilon() / 2.f})
    {
        const Math::Interpolator<float> instant(2.f, 4.f, range, Math::EasingMode::Smooth);
        EXPECT_FLOAT_EQ(instant.EasingStep(0.f), 1.f);
        EXPECT_FLOAT_EQ(instant.Lerp(0.f), 4.f);
        EXPECT_FLOAT_EQ(instant.Mix(0.f), 4.f);
    }
}

TEST(MathTest, InterpolatorQuaternionPathsUseEasedProgress)
{
    const glm::quat start = glm::angleAxis(0.f, glm::vec3(0.f, 0.f, 1.f));
    const glm::quat end = -glm::angleAxis(glm::radians(90.f), glm::vec3(0.f, 0.f, 1.f));
    const Math::Interpolator<glm::quat> interpolator(
        start, end, 2.f, Math::EasingMode::QuadricEaseIn);

    const glm::vec3 direction(1.f, 0.f, 0.f);
    const glm::vec3 shortPath = interpolator.Slerp(1.f) * direction;
    const glm::vec3 orientedPath = interpolator.Mix(1.f) * direction;
    EXPECT_NEAR(shortPath.x, std::cos(glm::radians(22.5f)), 1e-5f);
    EXPECT_NEAR(shortPath.y, std::sin(glm::radians(22.5f)), 1e-5f);
    EXPECT_NEAR(orientedPath.x, std::cos(glm::radians(-67.5f)), 1e-5f);
    EXPECT_NEAR(orientedPath.y, std::sin(glm::radians(-67.5f)), 1e-5f);

    const glm::quat linear = interpolator.Lerp(1.f);
    EXPECT_NEAR(linear.w, 0.75f * start.w + 0.25f * end.w, 1e-6f);
    EXPECT_NEAR(linear.z, 0.75f * start.z + 0.25f * end.z, 1e-6f);
}
