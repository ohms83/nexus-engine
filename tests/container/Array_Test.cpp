#include <gtest/gtest.h>

#include "nexus/container/Array.h"

using namespace nxs;

TEST(CircularArray, PreservesInsertionOrderWhenWrapping)
{
    CircularArray<int, 3> values;

    EXPECT_EQ(values.Push(1), 1);
    EXPECT_EQ(values.Push(2), 2);
    EXPECT_EQ(values.Push(3), 3);
    EXPECT_TRUE(values.Full());

    EXPECT_EQ(values.Push(4), 3);
    EXPECT_EQ(values.Size(), 3);
    EXPECT_EQ(values[0], 2);
    EXPECT_EQ(values[1], 3);
    EXPECT_EQ(values[2], 4);
    EXPECT_EQ(values.Front(), 2);
    EXPECT_EQ(values.Top(), 4);
    EXPECT_EQ(values.Prev(), 3);
}

TEST(CircularArray, PopsFromBothEndsAndCanBeReused)
{
    CircularArray<int, 3> values;
    values.Push(1);
    values.Push(2);
    values.Push(3);

    EXPECT_EQ(values.PopFront(), 1);
    EXPECT_EQ(values.Pop(), 3);
    EXPECT_EQ(values.Size(), 1);
    EXPECT_EQ(values.Top(), 2);

    values.Clear();
    EXPECT_TRUE(values.Empty());
    EXPECT_FALSE(values.Full());
    EXPECT_EQ(values.Capacity(), 3);
    EXPECT_EQ(values.Push(4), 1);
    EXPECT_EQ(values.Front(), 4);
}

TEST(CircularArray, RejectsAccessAndRemovalOutsideActiveRange)
{
    CircularArray<int, 2> values;

    EXPECT_THROW(values.At(0), std::out_of_range);
    EXPECT_THROW(values[0], std::out_of_range);
    EXPECT_THROW(values.Front(), std::out_of_range);
    EXPECT_THROW(values.Top(), std::out_of_range);
    EXPECT_THROW(values.Prev(), std::out_of_range);
    EXPECT_THROW(values.Pop(), std::out_of_range);
    EXPECT_THROW(values.PopFront(), std::out_of_range);

    values.Push(1);
    EXPECT_THROW(values.At(1), std::out_of_range);
    EXPECT_THROW(values.Prev(), std::out_of_range);
}

TEST(CircularArray, SupportsMoveAndEmplaceInsertion)
{
    CircularArray<std::unique_ptr<int>, 2> values;
    auto value = std::make_unique<int>(7);

    values.Push(std::move(value));
    values.Emplace(std::make_unique<int>(8));

    EXPECT_EQ(*values.At(0), 7);
    EXPECT_EQ(*values.At(1), 8);
}
