#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"
#include "nexus/debug/LogDispatcher.h"

#include <functional>

DECLARE_LOG_DLL_EXTERN(Console);

NXS_NAMESPACE
{
    class NXS_API ConsoleCommand
    {
    public:
        using Handler = std::function<void(const Array<std::string>&)>;
        ConsoleCommand(const std::string& name, Handler handler, const std::string& shortDesc = "", const std::string& desc = "") noexcept;
        virtual ~ConsoleCommand();

        void operator () (const Array<std::string>& params) const
        {
            m_handler(params);
        }

        std::string_view GetName() const { return m_name; }
        std::string_view GeShortDescription() const { return m_shortDesc; }
        std::string_view GeDescription() const { return m_description; }

    private:
        Handler m_handler = [](const Array<std::string>&) {};
        std::string m_name;
        std::string m_shortDesc;
        std::string m_description;
    };

    class NXS_API ConsoleVariable : public ConsoleCommand
    {
    public:
        ConsoleVariable(
            const std::string& name,
            const std::string& defaultValue,
            const std::string& shortDesc = "",
            const std::string& desc = "") noexcept;

        virtual void SetArgs(const Array<std::string>& args);
        virtual void SetArgs(const std::string& args);

        const std::string_view GetValue() const
        {
            return m_args;
        }

        int32_t GetInt() const;
        bool GetBool() const;
        float GetFloat() const;

        bool operator == (const ConsoleVariable& rhs) const;

    private:
        std::string m_args;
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
        NXS_API bool Execute(std::string_view functionName);
        NXS_API bool Execute(std::string_view functionName, std::string_view paramStr);
        NXS_API bool Execute(std::string_view functionName, const Array<std::string>& params);
        NXS_API ConsoleVariable& GetCVar(std::string_view varName);
        NXS_API Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands();

        //! Invalid command returning from GetCVar in case of error;
        NXS_API extern InvalidConsoleVariable invalid;
    }
}