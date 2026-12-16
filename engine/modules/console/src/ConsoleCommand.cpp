#include "nexus/console/ConsoleCommand.h"
#include "nexus/core/StringUtil.h"
#include "nexus/container/Dict.h"

DEFINE_LOG(Console);

namespace nxs
{
    namespace Console
    {
        static Dict<std::string_view, ConsoleCommand*> s_commands;
        static Dict<std::string_view, ConsoleVarriable*> s_variables;

        bool Execute(std::string_view name, const Array<std::string>& params)
        {
            const auto lower = StrUtil::ToLower(name);
            if (!s_commands.contains(lower)) {
                LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", name));
                return false;
            }
            auto command = s_commands.at(StrUtil::ToLower(lower));
            (*command)(params);
            return true;
        }

        bool Execute(std::string_view functionName, std::string_view paramStr)
        {
            return Execute(functionName, StrUtil::Split(paramStr, ' '));
        }

        const ConsoleVarriable& GetCVar(std::string_view name)
        {
            static ConsoleVarriable empty("");
            const auto lower = StrUtil::ToLower(name);
            if (!s_variables.contains(lower)) {
                LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", name));
                return empty;
            }
            return *s_variables.at(StrUtil::ToLower(name));
        }
        
        Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands()
        {
            Array<std::reference_wrapper<const ConsoleCommand>> commands;
            for (const auto entry : s_commands) {
                commands.push_back(*entry.second);
            }
            return commands;
        }

        Array<std::reference_wrapper<const ConsoleVarriable>> GetAllCVars()
        {
            Array<std::reference_wrapper<const ConsoleVarriable>> variables;
            for (const auto var : s_variables) {
                variables.push_back(*var.second);
            }
            return variables;
        }
    }
}

USING_NAMESPACE_NXS;

ConsoleEntry::ConsoleEntry(const std::string& name) noexcept
{
    m_name = StrUtil::ToLower(name);
}

ConsoleCommand::ConsoleCommand(const std::string& name, Handler handler) noexcept
    : ConsoleEntry(name)
    , m_handler(handler)
{
    NXS_ASSERT_MSG(
        !Console::s_commands.contains(GetName()),
        std::format("A console command with the name \"{}\" was already registered!!", name));
    Console::s_commands.emplace(GetName(), this);
}

ConsoleCommand::~ConsoleCommand()
{
    Console::s_commands.erase(GetName());
}

#define CVAR_ERROR_MSG(type) std::format("The \"{}\" variable can't be converted to {} type", GetName(), #type)

#define CVAR_PARSE(type, parser) \
    std::optional<type> result = parser(m_args); \
    if (!result.has_value()) LOG_WARNING(LogConsole, CVAR_ERROR_MSG(type)); \
    return *result;

ConsoleVarriable::ConsoleVarriable(const std::string& name) noexcept
    : ConsoleEntry(name)
{
    NXS_ASSERT_MSG(
        !Console::s_variables.contains(GetName()),
        std::format("A console variable with the name {} was already registered!!", name));
    Console::s_variables.emplace(GetName(), this);
}

ConsoleVarriable::~ConsoleVarriable()
{
    Console::s_variables.erase(GetName());
}

int32_t ConsoleVarriable::GetInt() const
{
    CVAR_PARSE(int32_t, StrUtil::ParseNumer<int32_t>);
}

bool ConsoleVarriable::GetBool() const
{
    CVAR_PARSE(bool, StrUtil::ParseBool);
}

float ConsoleVarriable::GetFloat() const
{
    CVAR_PARSE(float, StrUtil::ParseNumer<float>);
}