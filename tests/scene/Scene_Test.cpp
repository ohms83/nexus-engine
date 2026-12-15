#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/scene/system/SceneNodeTransformSystem.h"
#include <random>

USING_NAMESPACE_NXS;

class SceneTest : public ::testing::Test {
protected:
    Ref<Scene> scene;

    void SetUp() override {
        scene = std::make_shared<Scene>("Test Scene");
    }

    void TearDown() override {
        scene.reset();
    }
};

class SceneNodeBoundProbe : public SceneNode
{
public:
    using SceneNode::SceneNode;

    NODISCARD Sphere GetBoundingSphere() const override
    {
        return sphere;
    }
    virtual Box GetBoundingBox() const override
    {
        return box;
    }

    Sphere sphere{};
    Box box{};
};

TEST_F(SceneTest, SceneTest_PickClosetReturnsTheClosetNode)
{
    auto close = scene->EmplaceChild<SceneNodeBoundProbe>("Close");
    auto far = scene->EmplaceChild<SceneNodeBoundProbe>("Far");
    Ray ray (glm::vec3(0), glm::vec3(1, 0, 0));

    close->sphere = Sphere(glm::vec3(5, 0, 0), 1);
    far->sphere = Sphere(glm::vec3(10, 0, 0), 1);

    auto closet = scene->PickCloset(ray);
    ASSERT_EQ(closet, close);

    // Make the far's bounding sphere become closer by expanding its size.
    far->sphere.radius = 7;
    closet = scene->PickCloset(ray);
    ASSERT_EQ(closet, far);
}