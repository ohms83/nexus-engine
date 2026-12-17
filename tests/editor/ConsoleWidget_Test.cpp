#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "helpers/TestRenderingInterface.h"
#include "nexus/debug/LogDispatcher.h"
#include "nexus/editor/widget/ConsoleWidget.h"
#include "nexus/graphics/RenderSystem.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <cstring>

namespace
{
    class ConsoleWidgetTest : public testing::Test
    {
    protected:
        void SetUp() override
        {
            nxs::LogDispatcher::Init();
            ImGui::CreateContext();
            auto& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.DisplaySize = ImVec2(640.0f, 480.0f);
            io.DeltaTime = 1.0f / 60.0f;
            unsigned char* pixels = nullptr;
            int width = 0;
            int height = 0;
            io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
            console = std::make_unique<nxs::ConsoleWidget>();
            renderSystem = std::make_unique<nxs::RenderSystem>(nxs::NewRef<FakeRendering>(), nullptr);
        }

        void TearDown() override
        {
            console.reset();
            renderSystem.reset();
            ImGui::DestroyContext();
            nxs::LogDispatcher::Destroy();
        }

        void Draw()
        {
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(300, 200));
            console->Draw(*renderSystem);
            ImGui::Render();
        }

        ImGuiWindow* ScrollingRegion()
        {
            for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
            {
                if (std::strstr(window->Name, "ScrollingRegion") != nullptr)
                    return window;
            }
            return nullptr;
        }

        void ClickCheckbox(bool autoScroll)
        {
            ImGuiWindow* window = ImGui::FindWindowByName("Log - Console");
            ASSERT_NE(window, nullptr);
            const auto& style = ImGui::GetStyle();
            float x = window->Pos.x + style.WindowPadding.x + ImGui::GetFrameHeight() * 0.5f;
            if (autoScroll)
                x += ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize("Wrap Text").x + style.ItemSpacing.x;
            const float y = window->Pos.y + window->TitleBarHeight + style.WindowPadding.y + ImGui::GetFrameHeight() * 0.5f;
            auto& io = ImGui::GetIO();
            io.AddMousePosEvent(x, y);
            io.AddMouseButtonEvent(0, true);
            Draw();
            io.AddMouseButtonEvent(0, false);
            Draw();
        }

        void ClickScrollToBottom()
        {
            ImGuiWindow* window = ImGui::FindWindowByName("Log - Console");
            ASSERT_NE(window, nullptr);
            const auto& style = ImGui::GetStyle();
            auto& io = ImGui::GetIO();
            io.AddMousePosEvent(window->Pos.x + window->Size.x - style.WindowPadding.x - 5.0f,
                window->Pos.y + window->TitleBarHeight + style.WindowPadding.y + ImGui::GetFrameHeight() * 0.5f);
            io.AddMouseButtonEvent(0, true);
            Draw();
            io.AddMouseButtonEvent(0, false);
            Draw();
        }

        std::unique_ptr<nxs::ConsoleWidget> console;
        std::unique_ptr<nxs::RenderSystem> renderSystem;
    };
}

TEST_F(ConsoleWidgetTest, WrappingUsesVisibleWidthAndTreatsMessagesAsLiteralText)
{
    std::string message;
    for (int i = 0; i < 50; ++i)
        message += "literal %s %n text ";
    console->Log(nxs::LogLevel::Info, message);
    Draw();
    Draw();
    auto* region = ScrollingRegion();
    ASSERT_NE(region, nullptr);
    const float unwrappedHeight = region->ContentSize.y;
    EXPECT_GT(region->ScrollMax.x, 0.0f);

    ClickCheckbox(false);
    Draw();
    Draw();
    EXPECT_EQ(region->ScrollMax.x, 0.0f);
    EXPECT_GT(region->ContentSize.y, unwrappedHeight * 2.0f);

    ClickCheckbox(false);
    Draw();
    Draw();
    EXPECT_GT(region->ScrollMax.x, 0.0f);
    EXPECT_FLOAT_EQ(region->ContentSize.y, unwrappedHeight);
}

TEST_F(ConsoleWidgetTest, AutoScrollFollowsMessagesAndRespectsDisabledSetting)
{
    for (int i = 0; i < 60; ++i)
        console->Log(nxs::LogLevel::Info, "log line");
    Draw();
    Draw();
    Draw();
    auto* region = ScrollingRegion();
    ASSERT_NE(region, nullptr);
    ASSERT_GT(region->ScrollMax.y, 0.0f);
    EXPECT_FLOAT_EQ(region->Scroll.y, region->ScrollMax.y);

    ImGui::SetScrollY(region, 0.0f);
    Draw();
    console->Log(nxs::LogLevel::Info, "while scrolled up");
    Draw();
    Draw();
    EXPECT_FLOAT_EQ(region->Scroll.y, region->ScrollMax.y);

    console->Log(nxs::LogLevel::Info, "while at the bottom");
    Draw();
    Draw();
    EXPECT_FLOAT_EQ(region->Scroll.y, region->ScrollMax.y);

    ClickCheckbox(true);
    const float previousScroll = region->Scroll.y;
    console->Log(nxs::LogLevel::Info, "auto scroll disabled");
    Draw();
    Draw();
    EXPECT_FLOAT_EQ(region->Scroll.y, previousScroll);
    EXPECT_LT(region->Scroll.y, region->ScrollMax.y);

    auto& io = ImGui::GetIO();
    ImGuiWindow* window = ImGui::FindWindowByName("Log - Console");
    ASSERT_NE(window, nullptr);
    io.AddMousePosEvent(window->Pos.x + ImGui::GetStyle().WindowPadding.x + 10.0f,
        window->Pos.y + window->Size.y - ImGui::GetStyle().WindowPadding.y - ImGui::GetFrameHeight() * 0.5f);
    io.AddMouseButtonEvent(0, true);
    Draw();
    io.AddMouseButtonEvent(0, false);
    Draw();
    io.AddInputCharactersUTF8("echo test");
    Draw();
    io.AddKeyEvent(ImGuiKey_Enter, true);
    Draw();
    io.AddKeyEvent(ImGuiKey_Enter, false);
    Draw();
    Draw();
    EXPECT_FLOAT_EQ(region->Scroll.y, previousScroll);
    EXPECT_LT(region->Scroll.y, region->ScrollMax.y);

    ClickScrollToBottom();
    Draw();
    EXPECT_FLOAT_EQ(region->Scroll.y, region->ScrollMax.y);

    ClickScrollToBottom();
    Draw();
    ImGui::SetScrollY(region, 0.0f);
    Draw();
    Draw();
    EXPECT_FLOAT_EQ(region->Scroll.y, 0.0f);
}
