#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"
#include "nexus/debug/LogDispatcher.h"

#include <functional>

DECLARE_LOG_DLL_EXTERN(Console);

NXS_NAMESPACE
{
    namespace Console
    {
        enum class Error
        {
            //! No error
            None,
             //! Unknown command.
            Unknown,
             //!Invalid parameters
            InvalidParam
        };
    }

    class NXS_API ConsoleEntry
    {
    public:
        ConsoleEntry() = delete;
        explicit ConsoleEntry(const std::string& name, const std::string& shortDesc, const std::string& desc) noexcept;

        virtual ~ConsoleEntry();

        virtual Console::Error operator () (const Array<std::string>& params) = 0;

        bool operator == (const ConsoleEntry& rhs) const
        {
            return m_name == rhs.GetName();
        }

        bool operator < (const ConsoleEntry& rhs) const
        {
            return m_name < rhs.GetName();
        }

        std::string_view GetName() const { return m_name; }
        std::string_view GetShortDescription() const { return m_shortDesc; }
        std::string_view GetDescription() const { return m_description; }

    private:
        std::string m_name;
        std::string m_shortDesc;
        std::string m_description;
    };

    class NXS_API ConsoleCommand : public ConsoleEntry
    {
    public:
        using Handler = std::function<Console::Error(const Array<std::string>&)>;
        ConsoleCommand(const std::string& name, Handler handler, const std::string& shortDesc = "", const std::string& desc = "") noexcept;

        Console::Error operator () (const Array<std::string>& params) override
        {
            return m_handler(params);
        }

    private:
        Handler m_handler = [](const Array<std::string>&) { return Console::Error::Unknown; };
    };

    class NXS_API ConsoleVariable : public ConsoleEntry
    {
    public:
        ConsoleVariable(
            const std::string& name,
            const std::string& defaultValue,
            const std::string& shortDesc = "",
            const std::string& desc = "") noexcept;

        Console::Error operator () (const Array<std::string>& params) override
        {
            SetArgs(params);
            return Console::Error::None;
        }

        virtual void SetArgs(const Array<std::string>& args);
        virtual void SetArgs(const std::string& args);

        const std::string_view GetValue() const
        {
            return m_args;
        }

        int32_t GetInt() const;
        bool GetBool() const;
        float GetFloat() const;

    private:
        std::string m_args;
    };

    class NXS_API InvalidConsoleCommand final : public ConsoleCommand
    {
    public:
        InvalidConsoleCommand() noexcept;
    };

    class NXS_API InvalidConsoleVariable final : public ConsoleVariable
    {
    public:
        InvalidConsoleVariable() noexcept;

        void SetArgs(const Array<std::string>& args) override;
        void SetArgs(const std::string& args) override;
    };

    namespace Console
    {
        NXS_API Error Execute(std::string_view functionName);
        NXS_API Error Execute(std::string_view functionName, std::string_view paramStr);
        NXS_API Error Execute(std::string_view functionName, const Array<std::string>& params);
        NXS_API ConsoleCommand& GetCommand(std::string_view name);
        NXS_API ConsoleVariable& GetCVar(std::string_view name);
        NXS_API Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands();
        NXS_API Array<std::reference_wrapper<const ConsoleVariable>> GetAllCVars();

        struct Description
        {
            std::string_view name;
            std::string_view shortDesc;
            std::string_view longDesc;

            bool operator == (const Description& rhs) const
            {
                return name == rhs.name;
            }

            bool operator < (const Description& rhs) const
            {
                return name < rhs.name;
            }
        };
        NXS_API Description GetEntryDescription(std::string_view commands);
        NXS_API Array<Description> GetEntryDescriptions(const Array<std::string>& commands);

        NXS_API extern InvalidConsoleCommand invalidCmd;
        NXS_API extern InvalidConsoleVariable invalidCVar;
    }
}