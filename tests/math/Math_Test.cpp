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
        1.f,
        2.f,
        Math::EasingMode::Smooth);

    EXPECT_FLOAT_EQ(interpolator.Lerp(1.f), 0.5f);
    EXPECT_FLOAT_EQ(interpolator.Lerp(0.f), 0.f);
    EXPECT_FLOAT_EQ(interpolator.Lerp(2.f), 1.f);
}
