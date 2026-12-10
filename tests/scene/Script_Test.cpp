#include "gtest/gtest.h"
#include "nexus/Nexus.h"

USING_NAMESPACE_NXS;

namespace
{
    class ScriptProbe : public Script
    {
    public:
        IMPLEMENT_REFLECTION(ScriptProbe, Script);

        ScriptProbe() = default;
        explicit ScriptProbe(Ref<SceneNode> owner) : Script(owner) {}

        VariantData Serialize() const override { return VariantData::Map(); }
        bool Deserialize(const VariantData&) override { return true; }

        uint32_t beginCount = 0;
        uint32_t enableCount = 0;
        uint32_t disableCount = 0;
        uint32_t updateCount = 0;
        float lastDeltaTime = 0.0f;

    private:
        void OnBegin() override { ++beginCount; }
        void OnEnable() override { ++enableCount; }
        void OnDisable() override { ++disableCount; }
        void OnUpdate(float dt) override
        {
            ++updateCount;
            lastDeltaTime = dt;
        }
    };
}

TEST(ScriptTest, OwnerAndPriority)
{
    auto registry = nxs::NewRef<entt::registry>();
    auto owner = nxs::NewRef<SceneNode>(registry, "Owner");
    ScriptProbe script(owner);

    EXPECT_EQ(script.GetOwner(), owner);

    script.SetOwner(nullptr);
    EXPECT_EQ(script.GetOwner(), nullptr);

    script.SetPriority(42);
    EXPECT_EQ(script.GetPriority(), 42u);

    script.SetOwner(owner);
    EXPECT_EQ(script.GetOwner(), owner);
}

TEST(ScriptTest, UpdateRunsFirstFrameAndRepeatedUpdates)
{
    ScriptProbe script;

    script.Update(0.25f);
    EXPECT_EQ(script.enableCount, 1u);
    EXPECT_EQ(script.beginCount, 1u);
    EXPECT_EQ(script.updateCount, 1u);
    EXPECT_FLOAT_EQ(script.lastDeltaTime, 0.25f);

    script.Update(0.5f);
    EXPECT_EQ(script.enableCount, 1u);
    EXPECT_EQ(script.beginCount, 1u);
    EXPECT_EQ(script.updateCount, 2u);
    EXPECT_FLOAT_EQ(script.lastDeltaTime, 0.5f);
}

TEST(ScriptTest, EnableAndDisableTrackLifecycleCallbacks)
{
    ScriptProbe script;

    script.Enable(false);
    EXPECT_EQ(script.disableCount, 1u);

    script.Enable(false);
    EXPECT_EQ(script.disableCount, 1u);

    script.Update(1.0f);
    EXPECT_EQ(script.updateCount, 0u);
    EXPECT_EQ(script.enableCount, 0u);
    EXPECT_EQ(script.beginCount, 0u);

    script.Enable(true);
    EXPECT_EQ(script.enableCount, 1u);

    script.Enable(true);
    EXPECT_EQ(script.enableCount, 1u);

    script.Update(1.0f);
    EXPECT_EQ(script.enableCount, 1u);
    EXPECT_EQ(script.beginCount, 1u);
    EXPECT_EQ(script.updateCount, 1u);
}

TEST(ScriptTest, ReEnableDoesNotCallBeginAgainAfterFirstUpdate)
{
    ScriptProbe script;

    script.Update(0.1f);
    script.Enable(false);
    script.Enable(true);
    script.Update(0.2f);

    EXPECT_EQ(script.enableCount, 2u);
    EXPECT_EQ(script.beginCount, 1u);
    EXPECT_EQ(script.disableCount, 1u);
    EXPECT_EQ(script.updateCount, 2u);
}

TEST(ScriptTest, EnableBeforeFirstUpdateDefersDeferredEnable)
{
    ScriptProbe script;

    script.Enable(false);
    EXPECT_EQ(script.disableCount, 1u);
    script.Update(0.1f);
    EXPECT_EQ(script.beginCount, 0u);
    EXPECT_EQ(script.enableCount, 0u);
    EXPECT_EQ(script.updateCount, 0u);

    script.Enable(true);
    EXPECT_EQ(script.enableCount, 1u);
    script.Update(0.2f);

    EXPECT_EQ(script.beginCount, 1u);
    EXPECT_EQ(script.enableCount, 1u);
    EXPECT_EQ(script.updateCount, 1u);
}
