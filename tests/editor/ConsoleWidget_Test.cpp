#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "helpers/TestRenderingInterface.h"
#include "nexus/debug/LogDispatcher.h"
#include "nexus/editor/widget/ConsoleWidget.h"
#include "nexus/graphics/RenderSystem.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <cstring>
#include <map>

namespace
{
    class TestLogger : public nxs::ILogger
    {
    public:
        void Log(nxs::LogLevel, const std::string&) override {}
        void Flush() override {}
    };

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

        void FocusInput()
        {
            Draw();
            ImGuiWindow* window = ImGui::FindWindowByName("Log - Console");
            ASSERT_NE(window, nullptr);
            auto& io = ImGui::GetIO();
            io.AddMousePosEvent(window->Pos.x + ImGui::GetStyle().WindowPadding.x + 10.0f,
                window->Pos.y + window->Size.y - ImGui::GetStyle().WindowPadding.y - ImGui::GetFrameHeight() * 0.5f);
            io.AddMouseButtonEvent(0, true);
            Draw();
            io.AddMouseButtonEvent(0, false);
            Draw();
        }

        void PressKey(ImGuiKey key)
        {
            auto& io = ImGui::GetIO();
            io.AddKeyEvent(key, true);
            Draw();
            io.AddKeyEvent(key, false);
            Draw();
        }

        void Type(const std::string& text)
        {
            ImGui::GetIO().AddInputCharactersUTF8(text.c_str());
            Draw();
        }

        const char* InputText() const
        {
            return ImGui::GetCurrentContext()->InputTextState.TextA.Data;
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

TEST_F(ConsoleWidgetTest, MessagesUseLogLevelColorsAndInfoUsesTheme)
{
    ImGui::GetStyle().Colors[ImGuiCol_Text] = ImVec4(0.2f, 0.9f, 0.9f, 1.0f);
    console->ClearMessages();
    console->Log(nxs::LogLevel::Debug, "MMMM");
    console->Log(nxs::LogLevel::Info, "MMMM");
    console->Log(nxs::LogLevel::Warning, "MMMM");
    console->Log(nxs::LogLevel::Error, "MMMM");
    console->Log(nxs::LogLevel::Fatal, "MMMM");
    Draw();
    Draw();

    const auto* region = ScrollingRegion();
    ASSERT_NE(region, nullptr);
    auto* font = ImGui::GetIO().Fonts->Fonts[0];
    auto* baked = font->GetFontBaked(font->LegacySize);
    ASSERT_NE(baked, nullptr);
    const auto* glyph = baked->FindGlyph('M');
    ASSERT_NE(glyph, nullptr);
    std::map<float, ImU32> lines;
    for (const auto& vertex : region->DrawList->VtxBuffer)
    {
        if (vertex.uv.x == glyph->U0 && vertex.uv.y == glyph->V0)
            lines.emplace(vertex.pos.y, vertex.col);
    }
    ASSERT_EQ(lines.size(), 5);
    auto line = lines.begin();
    const ImVec4 debug = ImGui::ColorConvertU32ToFloat4((line++)->second);
    const ImU32 info = (line++)->second;
    const ImVec4 warning = ImGui::ColorConvertU32ToFloat4((line++)->second);
    const ImVec4 error = ImGui::ColorConvertU32ToFloat4((line++)->second);
    const ImVec4 fatal = ImGui::ColorConvertU32ToFloat4((line++)->second);
    EXPECT_NEAR(debug.x, debug.y, 0.01f);
    EXPECT_NEAR(debug.y, debug.z, 0.01f);
    EXPECT_EQ(info, ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_Text]));
    EXPECT_GT(warning.x, warning.z);
    EXPECT_GT(warning.y, warning.z);
    EXPECT_GT(error.x, error.y);
    EXPECT_GT(error.x, error.z);
    EXPECT_GT(fatal.x, fatal.y);
    EXPECT_GT(fatal.z, fatal.y);
    EXPECT_NE(ImGui::ColorConvertFloat4ToU32(error), ImGui::ColorConvertFloat4ToU32(fatal));
    EXPECT_TRUE(ImGui::GetCurrentContext()->ColorStack.empty());
}

TEST_F(ConsoleWidgetTest, EarlierMultilineRhiErrorsRetainTheirColor)
{
    console.reset();
    auto& dispatcher = nxs::LogDispatcher::Instance();
    dispatcher.AddLogger(nxs::NewRef<TestLogger>());
    dispatcher.Log(nxs::LogLevel::Error, "OpenGL", "MMMM\nMMMM");
    dispatcher.Log(nxs::LogLevel::Info, "OpenGL", "MMMM");
    console = std::make_unique<nxs::ConsoleWidget>();
    Draw();
    Draw();

    const auto* region = ScrollingRegion();
    ASSERT_NE(region, nullptr);
    auto* font = ImGui::GetIO().Fonts->Fonts[0];
    auto* baked = font->GetFontBaked(font->LegacySize);
    ASSERT_NE(baked, nullptr);
    const auto* glyph = baked->FindGlyph('M');
    ASSERT_NE(glyph, nullptr);
    std::map<float, ImU32> lines;
    for (const auto& vertex : region->DrawList->VtxBuffer)
    {
        if (vertex.uv.x == glyph->U0 && vertex.uv.y == glyph->V0)
            lines.emplace(vertex.pos.y, vertex.col);
    }
    ASSERT_EQ(lines.size(), 3);
    auto line = lines.begin();
    const ImU32 error = (line++)->second;
    EXPECT_EQ((line++)->second, error);
    const auto color = ImGui::ColorConvertU32ToFloat4(error);
    EXPECT_GT(color.x, color.y);
    EXPECT_GT(color.x, color.z);
    EXPECT_EQ((line++)->second, ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_Text]));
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

TEST_F(ConsoleWidgetTest, CommandHistoryNavigatesAndRestoresDraft)
{
    FocusInput();
    PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "");

    Type("first");
    PressKey(ImGuiKey_Enter);
    Type("second");
    PressKey(ImGuiKey_Enter);
    Type("  ");
    PressKey(ImGuiKey_Enter);
    Type("draft");

    ClickCheckbox(false);
    PressKey(ImGuiKey_UpArrow);
    FocusInput();
    EXPECT_STREQ(InputText(), "draft");

    PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "second");
    PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "first");
    PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "first");
    PressKey(ImGuiKey_DownArrow);
    EXPECT_STREQ(InputText(), "second");
    PressKey(ImGuiKey_DownArrow);
    EXPECT_STREQ(InputText(), "draft");
    PressKey(ImGuiKey_DownArrow);
    EXPECT_STREQ(InputText(), "draft");

    PressKey(ImGuiKey_UpArrow);
    Type(" edited");
    PressKey(ImGuiKey_Enter);
    PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "second edited");
    PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "second");
}

TEST_F(ConsoleWidgetTest, CommandHistoryRetainsNewestEntriesAtCapacity)
{
    FocusInput();
    for (int i = 0; i < 65; ++i)
    {
        Type("command" + std::to_string(i));
        PressKey(ImGuiKey_Enter);
    }

    for (int i = 0; i < 65; ++i)
        PressKey(ImGuiKey_UpArrow);
    EXPECT_STREQ(InputText(), "command1");
    PressKey(ImGuiKey_DownArrow);
    EXPECT_STREQ(InputText(), "command2");
}
