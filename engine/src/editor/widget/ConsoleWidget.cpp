//
// Created by nutta on 7/16/2025.
//
#include "editor/widget/ConsoleWidget.h"
#include "nexus/container/Array.h"

#include <algorithm>
#include <ranges>
#include <sstream>

#include "nexus/debug/LogDispatcher.h"
#include "nexus/debug/Logger.h"
#include "nexus/console/ConsoleCommand.h"

USING_NAMESPACE_NXS;

static ConsoleVarriable s_testVar(
    "test", "Hello World!", "Test variable"
);

ConsoleWidget::ConsoleWidget()
    : EditorWidget("Log - Console")
{
    memset(m_inputBuffer, 0, sizeof(m_inputBuffer));
    m_scrollToBottom = true;

    // Register built-in commands
    m_commands.emplace_back(NewPtr<ConsoleCommand>("help", [this](const Array<std::string>& args) {
        AddMessage("Available commands:");
        for (const auto command : GetAvailableCommands()) {
            AddMessage("- " + command);
        }
    }, "List all available commands."));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("echo", [&](Array<std::string> args) {
        if (args.size() > 1) {
            std::string message;
            for (size_t i = 1; i < args.size(); ++i) {
                message += args[i] + (i < args.size() - 1 ? " " : "");
            }
            AddMessage(message);
        }
    }, "Print text to the console."));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("clear", [&](Array<std::string> args) {
        m_messages.clear();
    }, "Clear the console"));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("dumpvar", [&](Array<std::string> args) {
        if (args.size() < 1) {
            LOG_ERROR(LogConsole, "Argument list can't be empty!");
            return;
        }
        auto& var = Console::GetCVar(args[0]);
        AddMessage(std::format("{}={}", var.GetName(), var.GetValue()));
    }, "Print out the values of the given variable to console."));

    // Example of a custom command
    AddMessage(LogDispatcher::Instance().Message());
}

ConsoleWidget::~ConsoleWidget()
{
}

void ConsoleWidget::Draw_Internal(RenderSystem& renderSystem)
{
    ImGui::Checkbox("Wrap Text", &m_textWrap);
    ImGui::SameLine();
    ImGui::Checkbox("Auto Scroll", &m_autoScroll);

    // Align the button to the right
    {
        ImGui::SameLine();
        const float buttonWidth = ImGui::CalcTextSize("Scroll To Bottom").x
            + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()
            + std::max(0.0f, ImGui::GetContentRegionAvail().x - buttonWidth));
        if (ImGui::Button("Scroll To Bottom")) {
            m_scrollToBottom =  true;
        }
    }
    ImGui::Separator();

    // Message log
    const float footer_height_to_reserve = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing();
    const ImGuiWindowFlags scrollFlags = m_textWrap ? ImGuiWindowFlags_None : ImGuiWindowFlags_HorizontalScrollbar;
    ImGui::BeginChild("ScrollingRegion", ImVec2(0, -footer_height_to_reserve), false, scrollFlags);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4, 1)); // Tighter spacing

    if (ImGui::BeginPopupContextWindow("Console Context Menu", ImGuiPopupFlags_MouseButtonRight)) {
        if (ImGui::MenuItem("Clear All", nullptr, false, true)) {
            m_messages.clear();
        }
        ImGui::EndPopup();
    }

    if (m_textWrap) {
        ImGui::PushTextWrapPos(0.0f);
    }
    for (const auto& message : m_messages) {
        ImGui::TextUnformatted(message.c_str());
    }
    if (m_textWrap) {
        ImGui::PopTextWrapPos();
    }

    if (m_scrollToBottom)
    {
        ImGui::SetScrollHereY(1.0f);
        m_scrollToBottom = false;
    }

    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::Separator();

    // Command input field
    const auto textInputHandler = [](ImGuiInputTextCallbackData* data) {
        auto* console = CAST<ConsoleWidget*>(data->UserData);
        return console->InputCallback(data);
    };
    constexpr auto inputTextFlags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackHistory;
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x);
    bool reclaim_focus = false;
    if (ImGui::InputText(
        "##Input", m_inputBuffer, IM_ARRAYSIZE(m_inputBuffer), inputTextFlags,
        textInputHandler,
        (void*)this))
    {
        HandleCommand();
        reclaim_focus = true;
    }
    ImGui::PopItemWidth();

    // Autofocus on the input field
    ImGui::SetItemDefaultFocus();
    if (reclaim_focus) {
        ImGui::SetKeyboardFocusHere(-1); // Focus on previous item
    }
}

void ConsoleWidget::Log(LogLevel level, const std::string& message)
{
    // TODO: Coloring messages based on log level.
    AddMessage(message);
}

Array<std::string> ConsoleWidget::ParseCommand(const std::string& input)
{
    Array<std::string> tokens;
    std::stringstream ss(input);
    std::string token;
    while (ss >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

void ConsoleWidget::HandleCommand()
{
    const std::string input = m_inputBuffer;
    m_messages.emplace_back("> " + input); // Echo the command

    if (const Array<std::string> args = ParseCommand(input); !args.empty())
    {
        std::string commandName = args[0];
        Array<std::string> params(args.begin()+1, args.end());
        // Convert to lowercase for case-insensitive lookup
        std::ranges::transform(commandName, commandName.begin(), ::tolower);

        if (!Console::Execute(commandName, params))
        {
            m_messages.emplace_back("Unknown command: " + commandName);
            m_messages.emplace_back("Available commands: ");

            std::string commands;
            for (const auto command : GetAvailableCommands())
            {
                commands += std::format("{}, ", command);
            }
            m_messages.push_back(commands);
        }
    }

    // Reset input buffer
    memset(m_inputBuffer, 0, sizeof(m_inputBuffer));
    m_scrollToBottom = m_autoScroll;
}

int ConsoleWidget::InputCallback(ImGuiInputTextCallbackData* data)
{
    return 0;
}

void ConsoleWidget::AddMessage(const std::string& message)
{
    m_messages.push_back(message);
    m_scrollToBottom = m_autoScroll;
}

Array<std::string> ConsoleWidget::GetAvailableCommands() const
{
    Array<std::string> commands;
    for (const auto command : Console::GetAllCommands())
    {
        const auto& cmd = command.get();
        std::string message = std::format("{} {}", cmd.GetName(), cmd.GeShortDescription());
        commands.emplace_back(message);
    }
    return commands;
}
