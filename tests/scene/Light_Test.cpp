//
// Created by nutta on 8/18/2025.
//
#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "helpers/FakeReflector.h"

USING_NAMESPACE_NXS;

namespace
{
    class LightTestReflector final : public FakeReflector
    {
    public:
        bool sawShadowFlag = false;
    private:
        bool VisitBool_Implement(const std::string& name, bool&) override
        {
            if (name == "Can Cast Shadows") sawShadowFlag = true;
            return false;
        }
    };
}

TEST(LightPropertiesTest, ShadowFlagRoundTripsAndLegacyDataDefaultsToEnabled)
{
    LightProperties light;
    EXPECT_TRUE(light.canCastShadows);
    light.canCastShadows = false;
    auto data = light.Serialize();
    LightProperties restored;
    ASSERT_TRUE(restored.Deserialize(data));
    EXPECT_FALSE(restored.canCastShadows);

    data.GetMap().erase("canCastShadows");
    LightProperties legacy;
    ASSERT_TRUE(legacy.Deserialize(data));
    EXPECT_TRUE(legacy.canCastShadows);
}
