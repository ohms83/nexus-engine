//
// Created by nutta on 7/16/2025.
//

#pragma once

#include <functional>
#include "nexus/container/Array.h"
#include <map>
#include <mutex>
#include <string>
#include "nexus/NxsDefine.h"

#include "EditorWidget.h"
#include "nexus/debug/Logger.h"
#include "sigslot/signal.hpp"

#include "imgui.h"

#define CONSOLE_INPUT_BUFFER_SIZE 1024

NXS_NAMESPACE
{
    class ConsoleCommand;
    /**
     * A debug console.
     */
    class ConsoleWidget final : public EditorWidget, public ILogger
    {
    public:
        // A command handler function type
        using CommandHandler = std::function<void(const Array<std::string>&)>;

        ConsoleWidget();
        ~ConsoleWidget() override;

        //! Add a message to the console
        void Log(LogLevel level, const std::string& message) override;
        void Flush() override {}
        void ClearMessages();

        void ShowHelp(const Array<std::string>& commands);
        void ListCommands();
        void ListVariables();

    protected:
        void Draw_Internal(RenderSystem& renderSystem) override;

    private:
        //! A simple parser for the command input string
        static Array<std::string> ParseCommand(const std::string& input);
        //! Command handling logic
        void HandleCommand();
        int InputCallback(ImGuiInputTextCallbackData* data);

        void AddMessage(const std::string& message, LogLevel level = LogLevel::Info);

        Array<std::string> GetAvailableCommands() const;

    private:
        char m_inputBuffer[CONSOLE_INPUT_BUFFER_SIZE] = {};
        Array<std::string> m_history;
        struct Message
        {
            std::string text;
            LogLevel level;
        };
        Array<Message> m_messages;
        // Messages can be added from worker threads (e.g. async loading logs)
        std::mutex m_messagesMutex;
        CircularArray<std::string, 64> m_commandHistory;
        int32_t m_historyIndex = -1;
        std::string m_historyDraft;
        Array<Ptr<ConsoleCommand>> m_commands;
        sigslot::connection m_logConnection;
        bool m_scrollToBottom = false;
        bool m_autoScroll = true;
        bool m_textWrap = false;
    };
}