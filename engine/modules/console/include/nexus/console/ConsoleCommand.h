#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"
#include "nexus/debug/LogDispatcher.h"

#include <functional>

DECLARE_LOG_DLL_EXTERN(Console);

NXS_NAMESPACE
{
    class NXS_API ConsoleEntry
    {
    public:
        ConsoleEntry() = delete;
        explicit ConsoleEntry(const std::string& name, const std::string& shortDesc, const std::string& desc) noexcept;

        virtual ~ConsoleEntry();

        virtual void operator () (const Array<std::string>& params) = 0;

        bool operator == (const ConsoleEntry& rhs) const
        {
            return m_name == rhs.GetName();
        }

        std::string_view GetName() const { return m_name; }
        std::string_view GeShortDescription() const { return m_shortDesc; }
        std::string_view GeDescription() const { return m_description; }

    private:
        std::string m_name;
        std::string m_shortDesc;
        std::string m_description;
    };

    class NXS_API ConsoleCommand : public ConsoleEntry
    {
    public:
        using Handler = std::function<void(const Array<std::string>&)>;
        ConsoleCommand(const std::string& name, Handler handler, const std::string& shortDesc = "", const std::string& desc = "") noexcept;

        void operator () (const Array<std::string>& params) override
        {
            m_handler(params);
        }

    private:
        Handler m_handler = [](const Array<std::string>&) {};
    };

    class NXS_API ConsoleVariable : public ConsoleEntry
    {
    public:
        ConsoleVariable(
            const std::string& name,
            const std::string& defaultValue,
            const std::string& shortDesc = "",
            const std::string& desc = "") noexcept;

        void operator () (const Array<std::string>& params) override
        {
            SetArgs(params);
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
        NXS_API Array<std::reference_wrapper<const ConsoleVariable>> GetAllCVars();

        //! Invalid command returning from GetCVar in case of error;
        NXS_API extern InvalidConsoleVariable invalid;
    }
}