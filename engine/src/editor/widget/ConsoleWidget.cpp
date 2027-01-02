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
#include "nexus/core/StringUtil.h"

USING_NAMESPACE_NXS;

namespace
{
    ImVec4 MessageColor(LogLevel level)
    {
        switch (level)
        {
        case LogLevel::Debug:   return ImVec4(0.65f, 0.65f, 0.65f, 1.0f);
        case LogLevel::Warning: return ImVec4(1.0f, 0.8f, 0.3f, 1.0f);
        case LogLevel::Error:   return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        case LogLevel::Fatal:   return ImVec4(1.0f, 0.3f, 0.8f, 1.0f);
        default:                return ImGui::GetStyleColorVec4(ImGuiCol_Text);
        }
    }
}

ConsoleWidget::ConsoleWidget()
    : EditorWidget("Log - Console")
{
    memset(m_inputBuffer, 0, sizeof(m_inputBuffer));
    m_scrollToBottom = true;

    // Register built-in commands
    m_commands.emplace_back(NewPtr<ConsoleCommand>("help", [this](const Array<std::string>& args) {
        ShowHelp(args);
        return Console::Error::None;
    }, "Display commands descriptions and usages."));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("listcvar", [this](const Array<std::string>& args) {
        ListVariables();
        return Console::Error::None;
    }, "List all available console variables."));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("listcmd", [this](const Array<std::string>& args) {
        ListCommands();
        return Console::Error::None;
    }, "List all available console commands."));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("clear", [&](Array<std::string> args) {
        ClearMessages();
        return Console::Error::None;
    }, "Clear the console"));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("log", [&](Array<std::string> args) {
        if (args.size() < 2) {
            return Console::Error::InvalidParam;
        }
        const auto& logLevelStr = args[0];
        LogLevel level = LogLevel::Info;
        if (logLevelStr == "info") {
            level = LogLevel::Info;
        }
        else if (logLevelStr == "debug") {
            level = LogLevel::Debug;
        }
        else if (logLevelStr == "warning") {
            level = LogLevel::Warning;
        }
        else if (logLevelStr == "error") {
            level = LogLevel::Error;
        }
        else if (logLevelStr == "fatal") {
            level = LogLevel::Fatal;
        }
        else {
            return Console::Error::InvalidParam ;
        }
        const auto message = StrUtil::Join(args.begin() + 1, args.end(), " ");
        LogDispatcher::Instance().Log(level, LogConsole, message);
        return Console::Error::None;
    }, "Printing out logs", "Usage: log <level> <message>\n  level can be only one of the following: info, debug, warning, error, or fatal."));
    m_commands.emplace_back(NewPtr<ConsoleCommand>("print", [&](Array<std::string> args) {
        if (args.size() < 1) {
            return Console::Error::InvalidParam;
        }
        auto& var = Console::GetCVar(args[0]);
        AddMessage(std::format("{}={}", var.GetName(), var.GetValue()));
        return Console::Error::None;
    }, "Print out the values of the given variable to console."));

    for (const auto& entry : LogDispatcher::Instance().GetHistory())
    {
        AddMessage(entry.message, entry.level);
    }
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
            ClearMessages();
        }
        ImGui::EndPopup();
    }

    if (m_textWrap) {
        ImGui::PushTextWrapPos(0.0f);
    }
    {
        std::lock_guard lock(m_messagesMutex);
        for (const auto& message : m_messages) {
            ImGui::PushStyleColor(ImGuiCol_Text, MessageColor(message.level));
            ImGui::TextUnformatted(message.text.c_str());
            ImGui::PopStyleColor();
        }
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
    AddMessage(message, level);
}

void ConsoleWidget::ClearMessages()
{
    std::lock_guard lock(m_messagesMutex);
    m_messages.clear();
}

void ConsoleWidget::ShowHelp(const Array<std::string>& commands)
{
    if (commands.empty())
    {
        ListCommands();
        AddMessage("");
        ListVariables();
        return;
    }

    const auto& registry = Console::GetEntryDescriptions(commands);
    for (const auto& cmdName : commands)
    {
        const auto lowerName = StrUtil::ToLower(cmdName);
        auto itr = std::ranges::find_if(registry, [lowerName](const Console::Description& desc) {
            return lowerName == desc.name;
        });
        if (itr == registry.end()) continue;

        AddMessage(std::format("{}: {}", cmdName, itr->shortDesc));
        AddMessage(std::format("{}", itr->longDesc));
    }
}

void ConsoleWidget::ListCommands()
{
    // Display all available commands.
    AddMessage("Available commands:");
    for (const auto command : Console::GetAllCommands()) {
        const auto& cmd = command.get();
        AddMessage(std::format("  {}: {}", cmd.GetName(), cmd.GetShortDescription()));
    }
}

void ConsoleWidget::ListVariables()
{
    // Display all available commands.
    AddMessage("Available variables:");
    for (const auto var : Console::GetAllCVars()) {
        const auto& v = var.get();
        AddMessage(std::format("  {}: {}", v.GetName(), v.GetShortDescription()));
    }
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
    AddMessage("> " + input); // Echo the command

    if (const Array<std::string> args = ParseCommand(input); !args.empty())
    {
        std::string commandName = args[0];
        Array<std::string> params(args.begin()+1, args.end());
        // Convert to lowercase for case-insensitive lookup
        std::ranges::transform(commandName, commandName.begin(), ::tolower);

        if (const auto error = Console::Execute(commandName, params); error != Console::Error::None)
        {
            switch (error)
            {
            case Console::Error::Unknown:
                AddMessage("Unknown command: " + commandName);
                AddMessage("Type \"help\" for all available commands.");
                break;
            case Console::Error::InvalidParam:
            {
                const auto parameters = StrUtil::Join(params, " ");
                std::string shortMessage = "Invalid parameters: ";
                shortMessage += parameters.empty() ? "Argument list can't be empty." : StrUtil::Join(params, " ");
                AddMessage(shortMessage);
                ShowHelp(Array<std::string> {commandName} );
            }
                break;
            
            default:
                break;
            }
        }
        m_commandHistory.Push(input);
    }

    m_historyIndex = -1;
    m_historyDraft.clear();

    // Reset input buffer
    memset(m_inputBuffer, 0, sizeof(m_inputBuffer));
    m_scrollToBottom = m_autoScroll;
}

int ConsoleWidget::InputCallback(ImGuiInputTextCallbackData* data)
{
    if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory || m_commandHistory.Empty())
        return 0;

    const int32_t previousIndex = m_historyIndex;
    if (data->EventKey == ImGuiKey_UpArrow)
    {
        if (m_historyIndex < 0)
        {
            m_historyDraft.assign(data->Buf, data->BufTextLen);
            m_historyIndex = static_cast<int32_t>(m_commandHistory.Size()) - 1;
        }
        else if (m_historyIndex > 0)
            --m_historyIndex;
    }
    else if (data->EventKey == ImGuiKey_DownArrow && m_historyIndex >= 0)
    {
        if (++m_historyIndex >= static_cast<int32_t>(m_commandHistory.Size()))
            m_historyIndex = -1;
    }

    if (m_historyIndex != previousIndex)
    {
        const auto& text = m_historyIndex < 0 ? m_historyDraft : m_commandHistory[m_historyIndex];
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, text.c_str());
    }
    return 0;
}

void ConsoleWidget::AddMessage(const std::string& message, LogLevel level)
{
    std::lock_guard lock(m_messagesMutex);
    m_messages.push_back({message, level});
    m_scrollToBottom = m_autoScroll;
}

Array<std::string> ConsoleWidget::GetAvailableCommands() const
{
    Array<std::string> commands;
    for (const auto command : Console::GetAllCommands())
    {
        const auto& cmd = command.get();
        std::string message = std::format("{} {}", cmd.GetName(), cmd.GetShortDescription());
        commands.emplace_back(message);
    }
    return commands;
}
