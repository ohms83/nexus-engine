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
        return m_sphere;
    }
    virtual Box GetBoundingBox() const override
    {
        return m_box;
    }

    void SetBound(const glm::vec3& pos, float extent)
    {
        m_box.center = m_sphere.center = pos;
        m_box.extent = glm::vec3(1) * extent;
        m_sphere.radius = extent;
    }

private:
    Sphere m_sphere{};
    Box m_box{};
};

TEST_F(SceneTest, SceneTest_PickClosetReturnsTheClosetNode)
{
    auto close = scene->EmplaceChild<SceneNodeBoundProbe>("Close");
    auto far = scene->EmplaceChild<SceneNodeBoundProbe>("Far");
    Ray ray (glm::vec3(0), glm::vec3(1, 0, 0));

    close->SetBound(glm::vec3(5, 0, 0), 1);
    far->SetBound(glm::vec3(10, 0, 0), 1);

    auto closet = scene->PickCloset(ray);
    ASSERT_EQ(closet, close.get());

    // Make the far's bounding sphere become closer by expanding its size.
    far->SetBound(glm::vec3(10, 0, 0), 7);
    closet = scene->PickCloset(ray);
    ASSERT_EQ(closet, far.get());
}