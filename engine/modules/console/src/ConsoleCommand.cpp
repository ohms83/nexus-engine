#include "nexus/console/ConsoleCommand.h"
#include "nexus/core/StringUtil.h"
#include "nexus/container/Dict.h"

DEFINE_LOG(Console);

namespace nxs
{
    namespace Console
    {
        static Dict<std::string_view, ConsoleCommand*> s_commands;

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

        ConsoleVarriable& GetCVar(std::string_view name)
        {
            static ConsoleVarriable empty("", "INVALID");
            const auto lower = StrUtil::ToLower(name);
            if (!s_commands.contains(lower)) {
                LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", name));
                return empty;
            }

            auto var = s_commands.at(StrUtil::ToLower(name));
            if (!var) {
                LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", name));
                return empty;
            }
            return *D_CAST<ConsoleVarriable*>(var);
        }
        
        Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands()
        {
            Array<std::reference_wrapper<const ConsoleCommand>> commands;
            for (const auto entry : s_commands) {
                commands.push_back(*entry.second);
            }
            return commands;
        }
    }
}

USING_NAMESPACE_NXS;

ConsoleCommand::ConsoleCommand(
    const std::string& name,
    Handler handler,
    const std::string& shortDesc,
    const std::string& desc) noexcept
    : m_name(StrUtil::ToLower(name))
    , m_handler(handler)
    , m_shortDesc(shortDesc)
    , m_description(desc)
{
    NXS_ASSERT_MSG(
        !Console::s_commands.contains(GetName()),
        std::format("A command with the name \"{}\" was already registered!!", name));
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

ConsoleVarriable::ConsoleVarriable(
    const std::string& name,
    const std::string& defaultValue,
    const std::string& shortDesc,
    const std::string& desc) noexcept
    : ConsoleCommand(name, [this](const Array<std::string>& params) {
        SetArgs(params);
    }, shortDesc, desc),
    m_args(defaultValue)
{
}

void ConsoleVarriable::SetArgs(const Array<std::string>& args)
{
    if (args.empty()) {
        LOG_WARNING(LogConsole, std::format("Empty arguments. Var={}", GetName()));
        return;
    }
    m_args = StrUtil::Join(args, " ");
}

void ConsoleVarriable::SetArgs(const std::string& args)
{
    m_args = args;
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