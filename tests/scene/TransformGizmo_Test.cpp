#include "nexus/editor/TransformGizmo.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/component/TransformComponent.h"

#include "gtest/gtest.h"
#include <glm/gtc/matrix_transform.hpp>
#include <limits>

using namespace nxs;

namespace
{
    void ExpectMatrixNear(const glm::mat4& actual, const glm::mat4& expected)
    {
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                EXPECT_NEAR(actual[column][row], expected[column][row], 0.0001f);
            }
        }
    }
}

TEST(TransformGizmo, AppliesWorldTransformUnderRotatedScaledParent)
{
    const auto scene = NewRef<Scene>("Scene");
    const auto parent = scene->EmplaceChild<SceneNode>("Parent");
    const auto child = parent->EmplaceChild<SceneNode>("Child");
    parent->SetPosition({4, -2, 1});
    parent->SetOrientation(glm::angleAxis(0.7f, glm::vec3(0, 1, 0)));
    parent->SetScale({2, 3, 4});

    glm::mat4 world(1.0f);
    world[0] = glm::vec4(1, 0.2f, 0, 0);
    world[1] = glm::vec4(0.3f, 2, 0, 0);
    world[3] = glm::vec4(8, 5, -2, 1);
    ASSERT_TRUE(editor::ApplyGizmoTransform(*child, world));
    ExpectMatrixNear(child->GetGlobalTransform(), world);
}

TEST(TransformGizmo, RejectsSingularParentAndNonFiniteTransforms)
{
    const auto scene = NewRef<Scene>("Scene");
    const auto parent = scene->EmplaceChild<SceneNode>("Parent");
    const auto child = parent->EmplaceChild<SceneNode>("Child");
    child->SetPosition({1, 2, 3});
    const auto original = child->GetLocalTransform();
    parent->SetScale({1, 0, 1});
    EXPECT_FALSE(editor::CanApplyGizmoTransform(*child));
    EXPECT_FALSE(editor::ApplyGizmoTransform(*child, glm::mat4(1)));
    ExpectMatrixNear(child->GetLocalTransform(), original);

    parent->SetScale({1, 1, 1});
    auto invalid = glm::mat4(1);
    invalid[3][0] = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(editor::ApplyGizmoTransform(*child, invalid));
    ExpectMatrixNear(child->GetLocalTransform(), original);

    child->RemoveComponent<TransformComponent>();
    EXPECT_FALSE(editor::CanApplyGizmoTransform(*child));
    EXPECT_FALSE(editor::ApplyGizmoTransform(*child, glm::mat4(1)));
}
