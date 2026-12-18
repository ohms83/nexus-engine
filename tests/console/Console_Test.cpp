#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/console/ConsoleCommand.h"

USING_NAMESPACE_NXS;

TEST(ConsoleTest, GetCVarReturnsCorrectVariables)
{
    auto cvar1 = NewPtr<ConsoleVariable>("hello", "world");
    auto cvar2 = NewPtr<ConsoleVariable>("world", "hello");
    ASSERT_EQ(cvar1->GetName(), Console::GetCVar("hello").GetName());
    ASSERT_EQ(cvar1->GetValue(), Console::GetCVar("hello").GetValue());
    ASSERT_EQ(cvar2->GetName(), Console::GetCVar("world").GetName());
    ASSERT_EQ(cvar2->GetValue(), Console::GetCVar("world").GetValue());
}

TEST(ConsoleTest, GetCVarLookupIsCaseInsensitive)
{
    auto cvar = NewPtr<ConsoleVariable>("SomeVariable", "initial");

    EXPECT_EQ(cvar.get(), &Console::GetCVar("SOMEVARIABLE"));
}

TEST(ConsoleTest, GetCVarReturnsInvalidForRegisteredCommand)
{
    auto command = NewPtr<ConsoleCommand>("hello", [](const Array<std::string>&) {});
    EXPECT_EQ(Console::invalid, Console::GetCVar("hello"));
}

TEST(ConsoleTest, GetAllCommandsReturnsOnlyCommands)
{
    auto command = NewPtr<ConsoleCommand>("test_command", [](const Array<std::string>&) {});
    auto cvar = NewPtr<ConsoleVariable>("test_command_variable", "value");

    bool foundCommand = false;
    bool foundVariable = false;
    for (const auto& entry : Console::GetAllCommands()) {
        if (entry.get().GetName() == "test_command") foundCommand = true;
        if (entry.get().GetName() == "test_command_variable") foundVariable = true;
    }

    EXPECT_TRUE(foundCommand);
    EXPECT_FALSE(foundVariable);
}

TEST(ConsoleTest, GetAllCVarReturnsOnlyVaiables)
{
    auto cvar = NewPtr<ConsoleVariable>("test_variable", "value");
    auto command = NewPtr<ConsoleCommand>("test_variable_command", [](const Array<std::string>&) {});

    bool foundVariable = false;
    bool foundCommand = false;
    for (const auto& entry : Console::GetAllCVars()) {
        if (entry.get().GetName() == "test_variable") foundVariable = true;
        if (entry.get().GetName() == "test_variable_command") foundCommand = true;
    }

    EXPECT_TRUE(foundVariable);
    EXPECT_FALSE(foundCommand);
}

TEST(ConsoleTest, GetUnregisteredCVarReturnsInvalid)
{
    ASSERT_EQ(Console::invalid, Console::GetCVar("hello"));
}

TEST(ConsoleTest, InvalidCVarIsNotExposedAsACommand)
{
    EXPECT_EQ(Console::invalid, Console::GetCVar("missing"));
    EXPECT_FALSE(Console::Execute(""));

    for (const auto& command : Console::GetAllCommands()) {
        EXPECT_FALSE(command.get().GetName().empty());
    }
}

TEST(ConsoleTest, InvalidCVarIsUnassignable)
{
    auto& cvar = Console::GetCVar("missing");
    EXPECT_EQ(Console::invalid, Console::GetCVar("missing"));
    EXPECT_DEATH({cvar.SetArgs("hello!!");}, "");
}

TEST(ConsoleTest, UnregisteredCVarAfterObjectDestroyed)
{
    auto cvar1 = NewPtr<ConsoleVariable>("hello", "world");
    ASSERT_EQ("hello", Console::GetCVar("hello").GetName());
    ASSERT_EQ("world", Console::GetCVar("hello").GetValue());
    cvar1.reset();

    ASSERT_EQ(Console::invalid, Console::GetCVar("hello"));
}

TEST(ConsoleTest, AssertOnDuplicated)
{
    // Neither variable or command can share the same name.
    auto cvar1 = NewPtr<ConsoleVariable>("hello", "world");
    EXPECT_DEATH({
        NewPtr<ConsoleCommand>("hello", [](const Array<std::string>&) {});
    }, "");
}

TEST(ConsoleTest, ExecuteLookupIsCaseInsensitive)
{
    int32_t calls = 0;
    auto command = NewPtr<ConsoleCommand>("SomeCommand", [&calls](const Array<std::string>&) {
        ++calls;
    });

    EXPECT_TRUE(Console::Execute("SOMECOMMAND"));
    EXPECT_EQ(1, calls);
}

TEST(ConsoleTest, ExecuteReturnsFalseForUnknownCommand)
{
    EXPECT_FALSE(Console::Execute("missing"));
}

TEST(ConsoleTest, ExecuteCorrectCommand)
{
    int32_t var1 = 0;
    int32_t var2 = 0;
    auto cmd1 = NewPtr<ConsoleCommand>("hello", [&var1](const Array<std::string>&) {
        var1++;
    });
    auto cmd2 = NewPtr<ConsoleCommand>("world", [&var2](const Array<std::string>&) {
        var2++;
    });

    ASSERT_TRUE(Console::Execute("hello"));
    ASSERT_EQ(var1, 1);
    ASSERT_EQ(var2, 0);

    var1 = 0;
    var2 = 0;
    ASSERT_TRUE(Console::Execute("world"));
    ASSERT_EQ(var1, 0);
    ASSERT_EQ(var2, 1);
}

TEST(ConsoleTest, ExecuteCorrectlyPassArguments)
{
    {
        int32_t argCount = 0;
        int32_t var = 0;
        auto cmd1 = NewPtr<ConsoleCommand>("hello", [&argCount, &var](const Array<std::string>& args) {
            argCount = args.size();
            if (args.size() > 1 && args[1] == "world") var++;
        });

        ASSERT_TRUE(Console::Execute("hello", Array<std::string> {"hello", "world"}));
        ASSERT_EQ(argCount, 2);
        ASSERT_EQ(var, 1);
    }
    {
        int32_t argCount = 0;
        int32_t var = 0;
        auto cmd1 = NewPtr<ConsoleCommand>("hello", [&argCount, &var](const Array<std::string>& args) {
            argCount = args.size();
            if (args.size() > 1 && args[1] == "world") var++;
        });

        ASSERT_TRUE(Console::Execute("hello", "hello world"));
        ASSERT_EQ(argCount, 2);
        ASSERT_EQ(var, 1);
    }
}

TEST(ConsoleTest, CVarSetArgsAndTypedConversions)
{
    auto cvar = NewPtr<ConsoleVariable>("settings", "default");

    cvar->SetArgs("42");
    EXPECT_EQ(42, cvar->GetInt());

    cvar->SetArgs(Array<std::string> {"hello", "world"});
    EXPECT_EQ("hello world", cvar->GetValue());

    cvar->SetArgs("YeS");
    EXPECT_TRUE(cvar->GetBool());

    cvar->SetArgs("3.25");
    EXPECT_FLOAT_EQ(3.25f, cvar->GetFloat());
}

TEST(ConsoleTest, InvalidCVarConversionsReturnSafeDefaults)
{
    auto cvar = NewPtr<ConsoleVariable>("invalid", "not-a-number");

    EXPECT_EQ(0, cvar->GetInt());
    EXPECT_FALSE(cvar->GetBool());
    EXPECT_FLOAT_EQ(0.0f, cvar->GetFloat());
}

TEST(ConsoleTest, EmptyCVarArgumentsLeaveValueUnchanged)
{
    auto cvar = NewPtr<ConsoleVariable>("settings", "initial");

    cvar->SetArgs(Array<std::string> {});

    EXPECT_EQ("initial", cvar->GetValue());
}