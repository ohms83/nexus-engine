#include "gtest/gtest.h"
#include "nexus/Nexus.h"

USING_NAMESPACE_NXS;

static Frustum MakePartitionTestFrustum(const glm::vec3& minCorner, const glm::vec3& maxCorner)
{
    Frustum frustum;
    frustum.planes[0] = Plane(glm::vec3(1, 0, 0), glm::vec3(minCorner.x, 0, 0));
    frustum.planes[1] = Plane(glm::vec3(-1, 0, 0), glm::vec3(maxCorner.x, 0, 0));
    frustum.planes[2] = Plane(glm::vec3(0, 1, 0), glm::vec3(0, minCorner.y, 0));
    frustum.planes[3] = Plane(glm::vec3(0, -1, 0), glm::vec3(0, maxCorner.y, 0));
    frustum.planes[4] = Plane(glm::vec3(0, 0, 1), glm::vec3(0, 0, minCorner.z));
    frustum.planes[5] = Plane(glm::vec3(0, 0, -1), glm::vec3(0, 0, maxCorner.z));
    return frustum;
}

class DefaultScenePartitionTest : public ::testing::Test
{
protected:
    Ref<Scene> scene;

    void SetUp() override
    {
        scene = std::make_shared<Scene>("Test Scene");
    }

    static Ref<SceneNode> AddMeshNode(
        const Ref<Scene>& testScene,
        const std::string& name,
        const glm::vec3& position,
        const glm::vec3& sphereCenter,
        float sphereRadius)
    {
        auto node = testScene->EmplaceChild<SceneNode>(name);
        node->SetPosition(position);
        auto mesh = std::make_shared<Mesh>(name);
        mesh->SetSphere(Sphere(sphereCenter, sphereRadius));
        // Set the bounding box to match the sphere bounds
        mesh->SetBox(Box(sphereCenter, glm::vec3(sphereRadius)));
        node->AddComponent<MeshComponent>()->SetMesh(mesh);
        return node;
    }
};

TEST_F(DefaultScenePartitionTest, StartsEmpty)
{
    DefaultScenePartition partition;
    HashSet<SceneNode*> results;

    partition.Query(MakePartitionTestFrustum(glm::vec3(-10), glm::vec3(10)), results);

    EXPECT_EQ(partition.GetNodeCount(), 0u);
    EXPECT_EQ(partition.GetDepth(), 1u);
    EXPECT_EQ(partition.GetMaxDepth(), 1u);
    EXPECT_EQ(partition.GetPartitionSize(), 1u);
    EXPECT_TRUE(results.empty());
    EXPECT_EQ(partition.GetBoundingBox().center, glm::vec3(0));
    EXPECT_EQ(partition.GetBoundingBox().extent, glm::vec3(0));
}

TEST_F(DefaultScenePartitionTest, AddNodeTracksNodeCountAndAllNodes)
{
    DefaultScenePartition partition;
    auto node = AddMeshNode(scene, "Node", glm::vec3(3, 0, 0), glm::vec3(0), 1.0f);

    partition.AddNode(node, node->GetBoundingBox());
    partition.AddNode(node, node->GetBoundingBox());

    Array<SceneNode*> results;
    partition.GetAllSceneNodes(results);

    EXPECT_EQ(partition.GetNodeCount(), 1u);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0], node.get());
}

TEST_F(DefaultScenePartitionTest, ComputeBoundUnionsMeshSpheres)
{
    DefaultScenePartition partition;
    auto left = AddMeshNode(scene, "Left", glm::vec3(-5, 0, 0), glm::vec3(0), 1.0f);
    auto right = AddMeshNode(scene, "Right", glm::vec3(5, 0, 0), glm::vec3(0), 1.0f);

    partition.AddNode(left, left->GetBoundingBox());
    partition.AddNode(right, right->GetBoundingBox());
    partition.ComputeBound();

    EXPECT_EQ(partition.GetBoundingBox().center, glm::vec3(0));
    EXPECT_EQ(partition.GetBoundingBox().extent, glm::vec3(6, 1, 1));
}

TEST_F(DefaultScenePartitionTest, QueryUsesCurrentMeshTransform)
{
    DefaultScenePartition partition;
    auto node = AddMeshNode(scene, "Moving", glm::vec3(10, 0, 0), glm::vec3(0), 1.0f);
    partition.AddNode(node, node->GetBoundingBox());

    node->SetPosition(glm::vec3(-10, 0, 0));

    HashSet<SceneNode*> outsideResults;
    partition.Query(MakePartitionTestFrustum(glm::vec3(8, -2, -2), glm::vec3(12, 2, 2)), outsideResults);
    EXPECT_TRUE(outsideResults.empty());

    HashSet<SceneNode*> insideResults;
    partition.Query(MakePartitionTestFrustum(glm::vec3(-12, -2, -2), glm::vec3(-8, 2, 2)), insideResults);
    ASSERT_EQ(insideResults.size(), 1u);
    EXPECT_EQ((*insideResults.begin())->GetId(), node->GetId());
}

TEST_F(DefaultScenePartitionTest, BoxAndSphereQueriesCullInactiveNodes)
{
    DefaultScenePartition partition;
    auto active = AddMeshNode(scene, "Active", glm::vec3(5, 0, 0), glm::vec3(0), 1.0f);
    auto inactive = AddMeshNode(scene, "Inactive", glm::vec3(-5, 0, 0), glm::vec3(0), 1.0f);
    inactive->Activate(false);

    partition.AddNode(active, active->GetBoundingBox());
    partition.AddNode(inactive, inactive->GetBoundingBox());

    HashSet<SceneNode*> boxResults;
    HashMap<Identifier, Geom::IntersectResult> intersects;
    partition.Query(Box(glm::vec3(5, 0, 0), glm::vec3(2)), boxResults, &intersects);
    ASSERT_EQ(boxResults.size(), 1u);

    auto node = *boxResults.begin();
    EXPECT_EQ(node->GetId(), active->GetId());

    auto& intersection = (*intersects.begin()).second;
    ASSERT_EQ(intersection.points.size(), 1u);
    EXPECT_GT(intersection.distance, 0.0f);

    HashSet<SceneNode*> sphereResults;
    partition.Query(Sphere(glm::vec3(-5, 0, 0), 2.0f), sphereResults);
    EXPECT_TRUE(sphereResults.empty());
}

TEST_F(DefaultScenePartitionTest, RemoveNodeAndRemoveAllNodesResetEntriesAndBounds)
{
    DefaultScenePartition partition;
    auto node = AddMeshNode(scene, "Node", glm::vec3(3, 0, 0), glm::vec3(0), 1.0f);
    partition.AddNode(node, node->GetBoundingBox());

    partition.RemoveNode(node->GetId());

    EXPECT_EQ(partition.GetNodeCount(), 0u);
    EXPECT_EQ(partition.GetBoundingBox().center, glm::vec3(0));
    EXPECT_EQ(partition.GetBoundingBox().extent, glm::vec3(0));

    auto another = AddMeshNode(scene, "Another", glm::vec3(-3, 0, 0), glm::vec3(0), 1.0f);
    partition.AddNode(another, another->GetBoundingBox());
    partition.RemoveAllNodes();

    Array<SceneNode*> results;
    partition.GetAllSceneNodes(results);
    EXPECT_EQ(partition.GetNodeCount(), 0u);
    EXPECT_TRUE(results.empty());
}
