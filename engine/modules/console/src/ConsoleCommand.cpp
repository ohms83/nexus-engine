#include "nexus/console/ConsoleCommand.h"
#include "nexus/container/Dict.h"
#include "nexus/core/StringUtil.h"

DEFINE_LOG(Console);

namespace nxs
{
    namespace Console
    {
        static Dict<std::string_view, ConsoleEntry*> s_commands;
        NXS_API_EXPORT InvalidConsoleCommand invalidCmd;
        NXS_API_EXPORT InvalidConsoleVariable invalidCVar;

        Error Execute(std::string_view functionName)
        {
            return Execute(functionName, Array<std::string>());
        }

        Error Execute(std::string_view functionName, std::string_view paramStr)
        {
            return Execute(functionName, StrUtil::Split(paramStr, ' '));
        }

        Error Execute(std::string_view functionName, const Array<std::string>& params)
        {
            const auto lower = StrUtil::ToLower(functionName);
            if (lower.empty() || !s_commands.contains(lower)) {
                LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable name!!", functionName));
                return Error::Unknown;
            }
            auto command = s_commands.at(lower);
            return (*command)(params);
        }

        template<typename T>
        T& Get(std::string_view name, T& invalid)
        {
            const auto lower = StrUtil::ToLower(name);
            if (!lower.empty() && s_commands.contains(lower)) {
                if (auto* cvar = D_CAST<T*>(s_commands.at(lower))) {
                    return *cvar;
                }
            }
            LOG_WARNING(LogConsole, std::format("\"{}\" is not a registered variable or command name!!", name));
            return invalid;
        }

        ConsoleCommand& GetCommand(std::string_view name)
        {
            return Get<ConsoleCommand>(name, invalidCmd);
        }

        ConsoleVariable& GetCVar(std::string_view name)
        {
            return Get<ConsoleVariable>(name, invalidCVar);
        }

        template<typename T>
        Array<std::reference_wrapper<const T>> GetAll()
        {
            Array<std::reference_wrapper<const T>> commands;
            for (const auto [name, entry] : s_commands)
            {
                T* cmd = D_CAST<T*>(entry);
                if (name.empty() || !cmd) continue;
                commands.push_back(*cmd);
            }
            return commands;
        }
        
        Array<std::reference_wrapper<const ConsoleCommand>> GetAllCommands()
        {
            return GetAll<ConsoleCommand>();
        }

        Array<std::reference_wrapper<const ConsoleVariable>> GetAllCVars()
        {
            return GetAll<ConsoleVariable>();
        }

        Description GetEntryDescription(std::string_view commands)
        {
            const auto lower = StrUtil::ToLower(commands);
            auto keyValue = s_commands.find(lower);
            if (keyValue == s_commands.end()) return {};
            const auto& entry = *keyValue->second;
            return Description {
                .name = entry.GetName(),
                .shortDesc = entry.GetShortDescription(),
                .longDesc = entry.GetDescription(),
            };
        }

        Array<Description> GetEntryDescriptions(const Array<std::string>& commands)
        {
            Array<Description> results;
            for (const auto& name : commands)
            {
                const auto lower = StrUtil::ToLower(name);
                auto keyValue = s_commands.find(lower);
                if (keyValue == s_commands.end()) continue;

                const auto& entry = *keyValue->second;
                results.emplace_back( Description {
                    .name = entry.GetName(),
                    .shortDesc = entry.GetShortDescription(),
                    .longDesc = entry.GetDescription(),
                });
            }
            return results;
        }
    }
}

USING_NAMESPACE_NXS;

ConsoleEntry::ConsoleEntry(const std::string& name, const std::string& shortDesc, const std::string& desc) noexcept
    : m_name(StrUtil::ToLower(name)), m_shortDesc(shortDesc), m_description(desc)
{
    // An entry with no name won't be registered to the commands registry.
    if (name.empty()) return;
    NXS_ASSERT_MSG(
        !Console::s_commands.contains(GetName()),
        std::format("A command or variable with the name \"{}\" was already registered!!", name));
    Console::s_commands.emplace(GetName(), this);
}

ConsoleEntry::~ConsoleEntry()
{
    Console::s_commands.erase(GetName());
}

ConsoleCommand::ConsoleCommand(
    const std::string& name,
    Handler handler,
    const std::string& shortDesc,
    const std::string& desc) noexcept
    : ConsoleEntry(name, shortDesc, desc)
    , m_handler(handler)
{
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
    : ConsoleEntry(name, shortDesc, desc),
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

InvalidConsoleCommand::InvalidConsoleCommand() noexcept
    : ConsoleCommand("", [](const Array<std::string>&) {
        NXS_ASSERT_MSG(false, "Can't execute invalid command!");
        return Console::Error::Unknown;
    }, "__INVALID__")
{

}

InvalidConsoleVariable::InvalidConsoleVariable() noexcept
    : ConsoleVariable("", "__INVALID__")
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
