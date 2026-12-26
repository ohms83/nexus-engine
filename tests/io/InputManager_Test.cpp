#include "gtest/gtest.h"
#include "nexus/debug/LogDispatcher.h"
#include "nexus/io/InputManager.h"

USING_NAMESPACE_NXS;

class InputManagerTest : public ::testing::Test
{
protected:
    void SetUp() override { LogDispatcher::Init(); }
    void TearDown() override { LogDispatcher::Destroy(); }
};

TEST_F(InputManagerTest, MouseAxisAccumulatesMotionAndResetsBetweenFrames)
{
    InputManager input;
    input.RegisterMouseAxisInputMap("turn", {MouseRecordState::Down, SDL_BUTTON_RIGHT, {0.25f, 0.5f}});
    input.OnMouseDown(SDL_BUTTON_RIGHT, 100.0f, 200.0f);
    input.OnMouseMove(104.0f, 198.0f);
    input.OnMouseMove(110.0f, 204.0f);

    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{-2.5f, -2.0f}));
    input.PostUpdate();
    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{0.0f, 0.0f}));

    input.OnMouseMove(112.0f, 205.0f);
    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{-0.5f, -0.5f}));
    input.PostUpdate();
    input.PostUpdate();
    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{0.0f, 0.0f}));
}

TEST_F(InputManagerTest, MouseAxisStartsFreshWhenButtonIsPressedAgain)
{
    InputManager input;
    input.RegisterMouseAxisInputMap("turn", {MouseRecordState::Down, SDL_BUTTON_RIGHT, {1.0f, 1.0f}});
    input.OnMouseDown(SDL_BUTTON_RIGHT, 10.0f, 20.0f);
    input.OnMouseMove(15.0f, 25.0f);
    input.PostUpdate();
    input.OnMouseUp(SDL_BUTTON_RIGHT, 15.0f, 25.0f);
    input.OnMouseMove(100.0f, 200.0f);
    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{0.0f, 0.0f}));

    input.OnMouseDown(SDL_BUTTON_RIGHT, 100.0f, 200.0f);
    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{0.0f, 0.0f}));
    input.OnMouseMove(102.0f, 197.0f);
    EXPECT_EQ(input.GetMouseAxisValue("turn"), (glm::vec2{-2.0f, 3.0f}));
}
