#include "gtest/gtest.h"
#include "nexus/editor/widget/PropertyWindow.h"
#include "nexus/ecs/Component.h"
#include "nexus/scene/SceneManager.h"

#include "imgui.h"

#include <vector>

namespace
{
    using nxs::ComponentID;
    using nxs::Entity;
    using nxs::IComponent;

    class BitfieldWidgetTest : public testing::Test
    {
    protected:
        void SetUp() override
        {
            ImGui::CreateContext();
            auto& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.DisplaySize = ImVec2(640.0f, 480.0f);
            io.DeltaTime = 1.0f / 60.0f;
            unsigned char* pixels = nullptr;
            int width = 0;
            int height = 0;
            io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        }

        void TearDown() override { ImGui::DestroyContext(); }

        bool Draw(nxs::PropertyWindow& window, uint32_t& value, ImVec2* itemCenter = nullptr)
        {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(400, 300));
            ImGui::Begin("Test");
            const bool changed = window.VisitBitfield("Flags", value, {
                {"Duplicate", 0x1u},
                {"Duplicate", 0x80000000u}
            });
            if (itemCenter)
            {
                const auto min = ImGui::GetItemRectMin();
                const auto max = ImGui::GetItemRectMax();
                *itemCenter = ImVec2((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
            }
            ImGui::End();
            ImGui::Render();
            return changed;
        }
    };

    class ScriptProbe : public nxs::Script
    {
    public:
        IMPLEMENT_REFLECTION(ScriptProbe, nxs::Script);

        nxs::VariantData Serialize() const override { return nxs::VariantData::Map(); }
        bool Deserialize(const nxs::VariantData&) override { return true; }

        void AcceptReflector(nxs::IReflector& reflector) override
        {
            enableId = ImGui::GetID("Enable");
            Script::AcceptReflector(reflector);
            const auto priorityMin = ImGui::GetItemRectMin();
            enableCenter = ImVec2(priorityMin.x + ImGui::GetFrameHeight() * 0.5f,
                priorityMin.y - ImGui::GetStyle().ItemSpacing.y - ImGui::GetFrameHeight() * 0.5f);
        }

        ImGuiID enableId = 0;
        ImVec2 enableCenter;
        int disableCount = 0;

    private:
        void OnDisable() override { ++disableCount; }
    };

    class OtherScriptProbe : public ScriptProbe
    {
    public:
        IMPLEMENT_REFLECTION(OtherScriptProbe, ScriptProbe);
    };

    class NestedObjectProbe : public nxs::IReflectable
    {
    public:
        IMPLEMENT_REFLECTION(NestedObjectProbe, nxs::IReflectable);

        nxs::VariantData Serialize() const override { return nxs::VariantData::Map(); }
        bool Deserialize(const nxs::VariantData&) override { return true; }
        void AcceptReflector(nxs::IReflector& reflector) override
        {
            ids.push_back(ImGui::GetID("Enabled"));
            reflector.VisitBool("Enabled", enabled);
        }

        std::vector<ImGuiID> ids;
        bool enabled = false;
    };

    class ComponentProbeBase : public nxs::IComponent
    {
    public:
        void AcceptReflector(nxs::IReflector& reflector) override
        {
            enableId = ImGui::GetID("Enabled");
            reflector.VisitBool("Enabled", enabled);
        }

        ImGuiID enableId = 0;
        bool enabled = false;
    };

    class FirstComponentProbe : public ComponentProbeBase
    {
    public:
        IMPLEMENT_COMPONENT_WITH_BASE(FirstComponentProbe, ComponentProbeBase);
    };

    class SecondComponentProbe : public ComponentProbeBase
    {
    public:
        IMPLEMENT_COMPONENT_WITH_BASE(SecondComponentProbe, ComponentProbeBase);
    };
}

TEST_F(BitfieldWidgetTest, TogglingHighBitPreservesUnlistedFlagsAndNotifiesOnce)
{
    nxs::SceneManager manager(nullptr, nullptr);
    nxs::PropertyWindow window(manager);
    uint32_t value = 0x00000041u;
    int notifications = 0;
    auto connection = window.onValueChangedEvent.connect([&notifications](const std::string& name) {
        EXPECT_EQ(name, "Flags");
        ++notifications;
    });

    ImVec2 center;
    EXPECT_FALSE(Draw(window, value, &center));
    ImGui::GetIO().AddMousePosEvent(center.x, center.y);
    ImGui::GetIO().AddMouseButtonEvent(0, true);
    EXPECT_FALSE(Draw(window, value));
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    EXPECT_TRUE(Draw(window, value));
    EXPECT_EQ(value, 0x80000041u);
    EXPECT_EQ(notifications, 1);

    ImGui::GetIO().AddMouseButtonEvent(0, true);
    EXPECT_FALSE(Draw(window, value));
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    EXPECT_TRUE(Draw(window, value));
    EXPECT_EQ(value, 0x00000041u);
    EXPECT_EQ(notifications, 2);
    window.onValueChangedEvent.disconnect(connection);
}

TEST_F(BitfieldWidgetTest, ScriptInstancesHaveIndependentInheritedPropertyIds)
{
    nxs::SceneManager manager(nullptr, nullptr);
    nxs::PropertyWindow window(manager);
    auto node = std::make_shared<nxs::SceneNode>(std::make_shared<entt::registry>(), "Node");
    auto first = std::make_shared<ScriptProbe>();
    auto second = std::make_shared<ScriptProbe>();
    auto third = std::make_shared<OtherScriptProbe>();
    node->AddScript(first);
    node->AddScript(second);
    node->AddScript(third);

    auto draw = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(400, 480));
        ImGui::Begin("Test");
        const auto outerId = ImGui::GetID("Outer");
        node->AcceptReflector(window);
        EXPECT_EQ(ImGui::GetID("Outer"), outerId);
        ImGui::End();
        ImGui::Render();
    };

    draw();
    const auto firstId = first->enableId;
    const auto secondId = second->enableId;
    const auto thirdId = third->enableId;
    EXPECT_NE(firstId, secondId);
    EXPECT_NE(firstId, thirdId);
    EXPECT_NE(secondId, thirdId);

    ImGui::GetIO().AddMousePosEvent(second->enableCenter.x, second->enableCenter.y);
    ImGui::GetIO().AddMouseButtonEvent(0, true);
    draw();
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    draw();
    EXPECT_EQ(first->enableId, firstId);
    EXPECT_EQ(second->enableId, secondId);
    EXPECT_EQ(third->enableId, thirdId);
    EXPECT_EQ(first->disableCount, 0);
    EXPECT_EQ(second->disableCount, 1);
    EXPECT_EQ(third->disableCount, 0);

    node->RemoveScript(first);
    node->RemoveScript(second);
    node->RemoveScript(third);
    first->SetOwner(nullptr);
    second->SetOwner(nullptr);
    third->SetOwner(nullptr);
}

TEST_F(BitfieldWidgetTest, NestedObjectsScopeRepeatedPropertyNames)
{
    nxs::SceneManager manager(nullptr, nullptr);
    nxs::PropertyWindow window(manager);
    NestedObjectProbe first;
    NestedObjectProbe second;

    ImGui::NewFrame();
    ImGui::Begin("Test");
    const auto outerId = ImGui::GetID("Outer");
    window.VisitObject("First", first);
    window.VisitObject("Second", second);
    window.VisitObject("Alias", first);
    EXPECT_EQ(ImGui::GetID("Outer"), outerId);
    ImGui::End();
    ImGui::Render();

    ASSERT_EQ(first.ids.size(), 2u);
    ASSERT_EQ(second.ids.size(), 1u);
    EXPECT_NE(first.ids[0], second.ids[0]);
    EXPECT_NE(first.ids[0], first.ids[1]);
}

TEST_F(BitfieldWidgetTest, ComponentsHaveIndependentInheritedPropertyIds)
{
    FirstComponentProbe::Register();
    SecondComponentProbe::Register();
    nxs::SceneManager manager(nullptr, nullptr);
    nxs::PropertyWindow window(manager);
    auto node = std::make_shared<nxs::SceneNode>(std::make_shared<entt::registry>(), "Node");
    auto* first = node->AddComponent<FirstComponentProbe>();
    auto* second = node->AddComponent<SecondComponentProbe>();

    ImGui::NewFrame();
    ImGui::Begin("Test");
    node->AcceptReflector(window);
    ImGui::End();
    ImGui::Render();

    EXPECT_NE(first->enableId, 0u);
    EXPECT_NE(second->enableId, 0u);
    EXPECT_NE(first->enableId, second->enableId);
}
