#include "nexus/console/ConsoleCommand.h"
#include "nexus/core/StringUtil.h"
#include "nexus/container/Dict.h"

DEFINE_LOG(Console);

namespace nxs
{
    namespace Console
    {
        static Dict<std::string_view, ConsoleCommand*> s_commands;
        NXS_API_EXPORT InvalidConsoleVariable invalid;

        bool Execute(std::string_view functionName)
        {
            return Execute(functionName, Array<std::string>());
        }

        bool Execute(std::string_view functionName, std::string_view paramStr)
        {
            return Execute(functionName, StrUtil::Split(paramStr, ' '));
        }

        bool Execute(std::string_view functionName, const Array<std::string>& params)
        {
            const auto lower = StrUtil::ToLower(functionName);
            if (lower.empty() || !s_commands.contains(lower)) {
                LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", functionName));
                return false;
            }
            auto command = s_commands.at(lower);
            (*command)(params);
            return true;
        }

        ConsoleVariable& GetCVar(std::string_view name)
        {
            const auto lower = StrUtil::ToLower(name);

            if (!lower.empty() && s_commands.contains(lower)) {
                if (auto* cvar = D_CAST<ConsoleVariable*>(s_commands.at(lower))) {
                    return *cvar;
                }
            }

            LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", name));
            return CAST<ConsoleVariable&>(invalid);
        }
        
        Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands()
        {
            Array<std::reference_wrapper<const ConsoleCommand>> commands;
            for (const auto entry : s_commands) {
                if (entry.first.empty()) continue;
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

#define CVAR_PARSE(type, parser, defaultValue) \
    if (const auto result = parser(m_args); result.has_value()) return *result; \
    LOG_WARNING(LogConsole, CVAR_ERROR_MSG(type)); \
    return defaultValue;

ConsoleVariable::ConsoleVariable(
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

#define CVAR_LOG_VALUE_CHANGED(newVar) \
    if (newVar.empty()) { \
        LOG_WARNING(LogConsole, std::format("Empty arguments. Var={}", GetName())); \
        return; \
    } \
    LOG_INFO(LogConsole, std::format("Variable changed. {}: {}=>{}", GetName(), m_args, newVar)); \

void ConsoleVariable::SetArgs(const Array<std::string>& args)
{
    const auto newVar = StrUtil::Join(args, " ");
    CVAR_LOG_VALUE_CHANGED(newVar);
    m_args = newVar;
}

void ConsoleVariable::SetArgs(const std::string& args)
{
    CVAR_LOG_VALUE_CHANGED(args);
    m_args = args;
}

int32_t ConsoleVariable::GetInt() const
{
    CVAR_PARSE(int32_t, StrUtil::ParseNumer<int32_t>, 0);
}

bool ConsoleVariable::GetBool() const
{
    CVAR_PARSE(bool, StrUtil::ParseBool, false);
}

float ConsoleVariable::GetFloat() const
{
    CVAR_PARSE(float, StrUtil::ParseNumer<float>, 0);
}

bool ConsoleVariable::operator == (const ConsoleVariable& rhs) const
{
    return rhs.GetName() == GetName();
}

InvalidConsoleVariable::InvalidConsoleVariable() noexcept
    : ConsoleVariable("", "INVALID")
{

}

void InvalidConsoleVariable::SetArgs(const Array<std::string>& args)
{
    NXS_ASSERT_MSG(false, "Assigning values to the invalid variable is not allowed!!");
}

void InvalidConsoleVariable::SetArgs(const std::string& args)
{
    NXS_ASSERT_MSG(false, "Assigning values to the invalid variable is not allowed!!");
}
