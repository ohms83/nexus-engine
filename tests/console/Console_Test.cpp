#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/console/ConsoleCommand.h"

USING_NAMESPACE_NXS;

TEST(ConsoleTest, GetCVarReturnsCorrectVariables)
{
    auto cvar1 = NewPtr<ConsoleVarriable>("hello", "world");
    auto cvar2 = NewPtr<ConsoleVarriable>("world", "hello");
    ASSERT_EQ(cvar1->GetName(), Console::GetCVar("hello").GetName());
    ASSERT_EQ(cvar1->GetValue(), Console::GetCVar("hello").GetValue());
    ASSERT_EQ(cvar2->GetName(), Console::GetCVar("world").GetName());
    ASSERT_EQ(cvar2->GetValue(), Console::GetCVar("world").GetValue());
}

TEST(ConsoleTest, GetCVarLookupIsCaseInsensitive)
{
    auto cvar = NewPtr<ConsoleVarriable>("SomeVariable", "initial");

    EXPECT_EQ(cvar.get(), &Console::GetCVar("SOMEVARIABLE"));
}

TEST(ConsoleTest, GetCVarReturnsInvalidForRegisteredCommand)
{
    auto command = NewPtr<ConsoleCommand>("hello", [](const Array<std::string>&) {});

    auto& cvar = Console::GetCVar("hello");
    EXPECT_EQ("", cvar.GetName());
    EXPECT_EQ("INVALID", cvar.GetValue());
}

TEST(ConsoleTest, GetUnregisteredCVarReturnsInvalid)
{
    ASSERT_EQ("", Console::GetCVar("hello").GetName());
    ASSERT_EQ("INVALID", Console::GetCVar("hello").GetValue());
}

TEST(ConsoleTest, InvalidCVarIsNotExposedAsACommand)
{
    EXPECT_EQ("INVALID", Console::GetCVar("missing").GetValue());
    EXPECT_FALSE(Console::Execute(""));

    for (const auto& command : Console::GetAllCommands()) {
        EXPECT_FALSE(command.get().GetName().empty());
    }
}

TEST(ConsoleTest, UnregisteredCVarAfterObjectDestroyed)
{
    auto cvar1 = NewPtr<ConsoleVarriable>("hello", "world");
    ASSERT_EQ("hello", Console::GetCVar("hello").GetName());
    ASSERT_EQ("world", Console::GetCVar("hello").GetValue());
    cvar1.reset();

    ASSERT_EQ("", Console::GetCVar("hello").GetName());
    ASSERT_EQ("INVALID", Console::GetCVar("hello").GetValue());
}

TEST(ConsoleTest, AssertOnDuplicated)
{
    // Neither variable or command can share the same name.
    auto cvar1 = NewPtr<ConsoleVarriable>("hello", "world");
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
    auto cvar = NewPtr<ConsoleVarriable>("settings", "default");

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
    auto cvar = NewPtr<ConsoleVarriable>("invalid", "not-a-number");

    EXPECT_EQ(0, cvar->GetInt());
    EXPECT_FALSE(cvar->GetBool());
    EXPECT_FLOAT_EQ(0.0f, cvar->GetFloat());
}

TEST(ConsoleTest, EmptyCVarArgumentsLeaveValueUnchanged)
{
    auto cvar = NewPtr<ConsoleVarriable>("settings", "initial");

    cvar->SetArgs(Array<std::string> {});

    EXPECT_EQ("initial", cvar->GetValue());
}