#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/Array.h"

#include <functional>

NXS_NAMESPACE
{
    class NXS_API ConsoleEntry
    {
    public:
        ConsoleEntry() = delete;
        explicit ConsoleEntry(const std::string& name) noexcept;
        virtual ~ConsoleEntry() = default;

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
        ConsoleCommand(const std::string& name, Handler handler) noexcept;
        virtual ~ConsoleCommand();

        void operator () (const Array<std::string>& params) const
        {
            m_handler(params);
        }

    private:
        Handler m_handler = [](const Array<std::string>&) {};
    };

    class NXS_API ConsoleVarriable : public ConsoleEntry
    {
    public:
        ConsoleVarriable(const std::string& name) noexcept;
        virtual ~ConsoleVarriable();

        int32_t GetInt() const;
        bool GetBool() const;
        float GetFloat() const;

    private:
        std::string m_args;
    };

    namespace Console
    {
        NXS_API bool Execute(std::string_view functionName, const Array<std::string>& params);
        NXS_API bool Execute(std::string_view functionName, std::string_view paramStr);
        NXS_API const ConsoleVarriable& GetCVar(std::string_view varName);
        NXS_API Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands();
        NXS_API Array<std::reference_wrapper<const ConsoleVarriable>> GetAllCVars();
    }
}