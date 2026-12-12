#include <gtest/gtest.h>

#include "nexus/core/Identifier.h"

#include <type_traits>
#include <unordered_map>

using namespace nxs;

static_assert(!std::is_same_v<Identifier, uint32_t>);
static_assert(std::is_convertible_v<Identifier, uint32_t>);

TEST(Identifier, DefaultsToInvalid)
{
    const Identifier id;

    EXPECT_FALSE(id.IsValid());
    EXPECT_EQ(id.Value(), NXS_INVALID_ID);
    EXPECT_EQ(id, NXS_INVALID_ID);
}

TEST(Identifier, ValidIdentifiersCanBeUsedAsHashKeys)
{
    const Identifier id{42};
    std::unordered_map<Identifier, int> values;
    values.emplace(id, 7);

    EXPECT_TRUE(id.IsValid());
    const uint32_t numericId = id;
    EXPECT_EQ(numericId, 42);
    EXPECT_TRUE(id == numericId);
    EXPECT_TRUE(numericId == id);
    EXPECT_EQ(values.at(Identifier{42}), 7);
}
