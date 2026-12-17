#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/scene/SceneProfiler.h"

USING_NAMESPACE_NXS;

static Frustum MakeTestFrustum(const glm::vec3& minCorner, const glm::vec3& maxCorner)
{
    Frustum frustum;
    // Left: x >= minCorner.x
    frustum.planes[0] = Plane(glm::vec3(1, 0, 0), glm::vec3(minCorner.x, 0, 0));
    // Right: x <= maxCorner.x
    frustum.planes[1] = Plane(glm::vec3(-1, 0, 0), glm::vec3(maxCorner.x, 0, 0));
    // Bottom: y >= minCorner.y
    frustum.planes[2] = Plane(glm::vec3(0, 1, 0), glm::vec3(0, minCorner.y, 0));
    // Top: y <= maxCorner.y
    frustum.planes[3] = Plane(glm::vec3(0, -1, 0), glm::vec3(0, maxCorner.y, 0));
    // Near: z >= minCorner.z
    frustum.planes[4] = Plane(glm::vec3(0, 0, 1), glm::vec3(0, 0, minCorner.z));
    // Far: z <= maxCorner.z
    frustum.planes[5] = Plane(glm::vec3(0, 0, -1), glm::vec3(0, 0, maxCorner.z));
    return frustum;
}

class QuadtreeTest : public ::testing::Test {
protected:
    Ref<Scene> scene;

    void SetUp() override {
        scene = NewRef<Scene>("Test Scene");
    }

    void TearDown() override {
        scene.reset();
    }
};

TEST_F(QuadtreeTest, EmptyTreeQueryReturnsNoResults)
{
    Quadtree tree(4, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));
    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(-50.0f), glm::vec3(50.0f));

    tree.Query(frustum, results);
    EXPECT_TRUE(results.empty());
}

TEST_F(QuadtreeTest, SingleNodeInsideFrustumIsReturned)
{
    Quadtree tree(4, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));
    auto node = scene->EmplaceChild<SceneNode>("NodeA");

    tree.AddNode(node, Box(glm::vec3(10.0f, 0.0f, 10.0f), glm::vec3(2.0f)));

    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(0.0f, -10.0f, 0.0f), glm::vec3(20.0f, 10.0f, 20.0f));

    tree.Query(frustum, results);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ((*results.begin())->GetId(), node->GetId());
}

TEST_F(QuadtreeTest, SingleNodeOutsideFrustumIsCulled)
{
    Quadtree tree(4, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));
    auto node = scene->EmplaceChild<SceneNode>("NodeA");

    tree.AddNode(node, Box(glm::vec3(80.0f, 0.0f, 80.0f), glm::vec3(2.0f)));

    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(-50.0f), glm::vec3(0.0f));

    tree.Query(frustum, results);
    EXPECT_TRUE(results.empty());
}

TEST_F(QuadtreeTest, InactiveNodeIsCulled)
{
    Quadtree tree(4, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));
    auto node = scene->EmplaceChild<SceneNode>("NodeA");
    node->Activate(false);

    tree.AddNode(node, Box(glm::vec3(10.0f, 0.0f, 10.0f), glm::vec3(2.0f)));

    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(-50.0f), glm::vec3(50.0f));

    tree.Query(frustum, results);
    EXPECT_TRUE(results.empty());
}

TEST_F(QuadtreeTest, SubdivisionOnCapacityExceeded)
{
    // maxDepth = 2, partitionSize = 2, root bound = [-100, 100]
    Quadtree tree(2, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");

    // Place them in different quadrants:
    // PlusXPlusZ: center at (50, 0, 50)
    tree.AddNode(node1, Box(glm::vec3(50.0f, 0.0f, 50.0f), glm::vec3(5.0f)));
    // MinusXMinusZ: center at (-50, 0, -50)
    tree.AddNode(node2, Box(glm::vec3(-50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));

    // Before exceeding partitionSize, no quadrants
    EXPECT_EQ(tree.GetQuadrants().size(), 0u);
    EXPECT_EQ(tree.GetNodeCount(), 2u);

    // Adding 3rd node triggers subdivision
    // MinusXPlusZ: center at (-50, 0, 50)
    tree.AddNode(node3, Box(glm::vec3(-50.0f, 0.0f, 50.0f), glm::vec3(5.0f)));

    EXPECT_EQ(tree.GetQuadrants().size(), 4u);
    EXPECT_EQ(tree.GetNodeCount(), 0u); // Parent nodeList cleared after subdivision

    // Query only the PlusXPlusZ quadrant
    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(20.0f, -50.0f, 20.0f), glm::vec3(80.0f, 50.0f, 80.0f));
    tree.Query(frustum, results);

    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ((*results.begin())->GetId(), node1->GetId());
}

TEST_F(QuadtreeTest, MaxDepthPreventsInfiniteSubdivision)
{
    // maxDepth = 1, partitionSize = 2
    Quadtree tree(1, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    // Add 4 nodes into the same quadrant (+X, +Z)
    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");
    auto node4 = scene->EmplaceChild<SceneNode>("Node4");

    tree.AddNode(node1, Box(glm::vec3(50.0f, 0.0f, 50.0f), glm::vec3(2.0f)));
    tree.AddNode(node2, Box(glm::vec3(51.0f, 0.0f, 51.0f), glm::vec3(2.0f)));
    tree.AddNode(node3, Box(glm::vec3(52.0f, 0.0f, 52.0f), glm::vec3(2.0f)));
    tree.AddNode(node4, Box(glm::vec3(53.0f, 0.0f, 53.0f), glm::vec3(2.0f)));

    // Root should have subdivided to depth 1
    ASSERT_EQ(tree.GetQuadrants().size(), 4u);

    // Quadrant 0 (PlusXPlusZ) at depth 1 should have reached maxDepth (1),
    // so it should NOT subdivide further even with > partitionSize nodes.
    const auto quad0 = CAST<Quadtree::TreeNode*>(tree.GetQuadrants()[0]);
    EXPECT_EQ(quad0->GetDepth(), 1u);
    EXPECT_EQ(quad0->GetChildren().size(), 0u);
    EXPECT_EQ(quad0->GetNodeCount(), 4u);
}

TEST_F(QuadtreeTest, SpanningNodeDoesNotProduceDuplicateQueryResults)
{
    Quadtree tree(2, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    // Create 3 nodes so the tree subdivides
    auto nodeA = scene->EmplaceChild<SceneNode>("NodeA");
    auto nodeB = scene->EmplaceChild<SceneNode>("NodeB");
    // Node spanning the origin (0,0,0), overlapping all 4 quadrants
    auto nodeSpanning = scene->EmplaceChild<SceneNode>("NodeSpanning");

    tree.AddNode(nodeA, Box(glm::vec3(60.0f, 0.0f, 60.0f), glm::vec3(5.0f)));
    tree.AddNode(nodeB, Box(glm::vec3(-60.0f, 0.0f, -60.0f), glm::vec3(5.0f)));
    tree.AddNode(nodeSpanning, Box(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(15.0f)));

    EXPECT_EQ(tree.GetQuadrants().size(), 4u);

    // Query with a large frustum that intersects all 4 quadrants
    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(-80.0f), glm::vec3(80.0f));
    tree.Query(frustum, results);

    // All 3 nodes must be present, and nodeSpanning must appear EXACTLY ONCE
    EXPECT_EQ(results.size(), 3u);

    size_t spanningCount = 0;
    for (const auto& result : results)
    {
        if (result->GetId() == nodeSpanning->GetId()) ++spanningCount;
    }
    EXPECT_EQ(spanningCount, 1u);
}

TEST_F(QuadtreeTest, RemoveNodeRemovesFromLeavesAndQuadrants)
{
    Quadtree tree(2, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");

    tree.AddNode(node1, Box(glm::vec3(50.0f, 0.0f, 50.0f), glm::vec3(5.0f)));
    tree.AddNode(node2, Box(glm::vec3(-50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));
    tree.AddNode(node3, Box(glm::vec3(50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));

    // Verify all 3 returned initially
    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(-100.0f), glm::vec3(100.0f));
    tree.Query(frustum, results);
    EXPECT_EQ(results.size(), 3u);

    // Remove node2
    tree.RemoveNode(node2->GetId());

    results.clear();
    tree.Query(frustum, results);
    EXPECT_EQ(results.size(), 2u);

    for (const auto& result : results)
    {
        EXPECT_NE(result->GetId(), node2->GetId());
    }
}

TEST_F(QuadtreeTest, UpdateNodeMovesNodeToNewQuadrant)
{
    Quadtree tree(2, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");

    tree.AddNode(node1, Box(glm::vec3(50.0f, 0.0f, 50.0f), glm::vec3(5.0f)));
    tree.AddNode(node2, Box(glm::vec3(-50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));
    tree.AddNode(node3, Box(glm::vec3(50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));

    // Move node2 from (-50, 0, -50) to (+70, 0, +70) in PlusXPlusZ
    tree.UpdateNode(node2->GetId(), Box(glm::vec3(70.0f, 0.0f, 70.0f), glm::vec3(5.0f)));

    // Query MinusXMinusZ: node2 should NO LONGER be there
    HashSet<SceneNode*> resultsMinus;
    Frustum frustumMinus = MakeTestFrustum(glm::vec3(-90.0f, -50.0f, -90.0f), glm::vec3(-10.0f, 50.0f, -10.0f));
    tree.Query(frustumMinus, resultsMinus);
    EXPECT_EQ(resultsMinus.size(), 0u);

    // Query PlusXPlusZ: both node1 and node2 should be there
    HashSet<SceneNode*> resultsPlus;
    Frustum frustumPlus = MakeTestFrustum(glm::vec3(10.0f, -50.0f, 10.0f), glm::vec3(90.0f, 50.0f, 90.0f));
    tree.Query(frustumPlus, resultsPlus);
    EXPECT_EQ(resultsPlus.size(), 2u);
}

TEST_F(QuadtreeTest, RemoveAllNodesResetsTree)
{
    Quadtree tree(2, 2, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");

    tree.AddNode(node1, Box(glm::vec3(50.0f, 0.0f, 50.0f), glm::vec3(5.0f)));
    tree.AddNode(node2, Box(glm::vec3(-50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));
    tree.AddNode(node3, Box(glm::vec3(50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));

    EXPECT_EQ(tree.GetQuadrants().size(), 4u);

    tree.RemoveAllNodes();
    EXPECT_EQ(tree.GetQuadrants().size(), 0u);
    EXPECT_EQ(tree.GetNodeCount(), 0u);

    HashSet<SceneNode*> results;
    Frustum frustum = MakeTestFrustum(glm::vec3(-100.0f), glm::vec3(100.0f));
    tree.Query(frustum, results);
    EXPECT_TRUE(results.empty());
}

TEST_F(QuadtreeTest, SceneCameraVisibilityCullingWithPartition)
{
    auto partition = NewRef<Quadtree>(4, 2, Box(glm::vec3(0.0f), glm::vec3(1000.0f)));
    scene->SetPartition(partition);

    auto mesh = NewRef<Mesh>("Mesh");
    mesh->SetSphere(Sphere(glm::vec3(0.0f), 2.0f));
    mesh->SetBox(Box(glm::vec3(0.0f), glm::vec3(2.0f)));

    auto nodeVisible = scene->EmplaceChild<SceneNode>("VisibleNode");
    nodeVisible->AddComponent<MeshComponent>()->SetMesh(mesh);
    nodeVisible->SetPosition(glm::vec3(0.0f, 0.0f, -50.0f));

    auto nodeBehindCamera = scene->EmplaceChild<SceneNode>("BehindNode");
    nodeBehindCamera->AddComponent<MeshComponent>()->SetMesh(mesh);
    nodeBehindCamera->SetPosition(glm::vec3(0.0f, 0.0f, 50.0f));

    auto nodeFarAway = scene->EmplaceChild<SceneNode>("FarAwayNode");
    nodeFarAway->AddComponent<MeshComponent>()->SetMesh(mesh);
    nodeFarAway->SetPosition(glm::vec3(500.0f, 0.0f, -50.0f));

    auto camera = scene->EmplaceChild<Camera>("MainCamera");
    camera->SetProjection(60.0f, 800.0f, 600.0f, 0.1f, 200.0f);
    scene->RefreshPartition();

    const auto viewContext = camera->CreateViewContext(*scene);
    EXPECT_NE(std::ranges::find(viewContext.visibleNodes, nodeVisible.get()), viewContext.visibleNodes.end());
    EXPECT_EQ(std::ranges::find(viewContext.visibleNodes, nodeBehindCamera.get()), viewContext.visibleNodes.end());
    EXPECT_EQ(std::ranges::find(viewContext.visibleNodes, nodeFarAway.get()), viewContext.visibleNodes.end());

    const auto visibleMeshCount = std::ranges::count_if(viewContext.visibleNodes, [](const SceneNode* node) {
        return node && node->GetComponent<MeshComponent>() != nullptr;
    });
    EXPECT_EQ(visibleMeshCount, 1);
}

TEST_F(QuadtreeTest, GetQuadrantReturnCorrectQuadrant)
{
    Quadtree tree(2, 1, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");
    auto node4 = scene->EmplaceChild<SceneNode>("Node4");
    std::array<Ref<SceneNode>, 4> nodeList = {
        node1, node2, node3, node4
    };

    // PlusXPlusZ
    tree.AddNode(node1, Box(glm::vec3( 50.0f, 0.0f,  50.0f), glm::vec3(5.0f)));
    // MinusXPlusZ
    tree.AddNode(node2, Box(glm::vec3(-50.0f, 0.0f,  50.0f), glm::vec3(5.0f)));
    // MinusXMinusZ
    tree.AddNode(node3, Box(glm::vec3(-50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));
    // PlusXMinusZ
    tree.AddNode(node4, Box(glm::vec3( 50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));

    for (int i = 0; i < INT_CAST(Quadtree::Quadrant::Num); ++i)
    {
        const auto q = CAST<Quadtree::Quadrant>(i);
        auto subTree = tree.GetQuadrant(q);
        ASSERT_NE(subTree, nullptr);
        // Check for the correct quadrant
        ASSERT_EQ(subTree->quadrant, q);
        const auto& child = subTree->nodeList[0];
        // Check whether the child node is correctly stored
        ASSERT_EQ(child.node.lock(), nodeList[i]);
    }
}

TEST_F(QuadtreeTest, TreeNodeGetAllNodesReturnAllNodesInSubTree)
{
    Quadtree tree(2, 1, Box(glm::vec3(0.0f), glm::vec3(100.0f)));

    auto node1 = scene->EmplaceChild<SceneNode>("Node1");
    auto node2 = scene->EmplaceChild<SceneNode>("Node2");
    auto node3 = scene->EmplaceChild<SceneNode>("Node3");
    auto node4 = scene->EmplaceChild<SceneNode>("Node4");

    tree.AddNode(node1, Box(glm::vec3(50.0f, 0.0f, 50.0f), glm::vec3(5.0f)));
    tree.AddNode(node2, Box(glm::vec3(70.0f, 0.0f, 70.0f), glm::vec3(5.0f)));
    tree.AddNode(node3, Box(glm::vec3(50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));
    tree.AddNode(node4, Box(glm::vec3(-50.0f, 0.0f, -50.0f), glm::vec3(5.0f)));

    auto subTree = tree.GetQuadrant(Quadtree::Quadrant::PlusXPlusZ);
    ASSERT_NE(subTree, nullptr);
    auto nodes = subTree->GetAllNodes();
    ASSERT_TRUE(nodes.contains(node1.get()));
    ASSERT_TRUE(nodes.contains(node2.get()));
    ASSERT_FALSE(nodes.contains(node3.get()));
    ASSERT_FALSE(nodes.contains(node4.get()));

    auto leaf = subTree->GetChildren()[0];
    ASSERT_NE(leaf, nullptr);
    nodes = leaf->GetAllNodes();
    ASSERT_TRUE(nodes.contains(node1.get()));
    ASSERT_TRUE(nodes.contains(node2.get()));
    ASSERT_FALSE(nodes.contains(node3.get()));
    ASSERT_FALSE(nodes.contains(node4.get()));
}

#ifdef NXS_PROFILE_ENABLE
namespace
{
    class ProfilerTestLogger : public ILogger
    {
    public:
        void Log(LogLevel, const std::string&) override {}
        void Flush() override {}
    };

    size_t StartProfilerLogCapture()
    {
        LogDispatcher::Instance().AddLogger(NewRef<ProfilerTestLogger>());
        return LogDispatcher::Instance().Message().size();
    }
}

TEST_F(QuadtreeTest, ProfilerCountsUniqueCulledNodesAndExcludesReturnedSpanningNodes)
{
    auto tree = NewRef<Quadtree>(1, 1, Box(glm::vec3(0), glm::vec3(100)));
    scene->SetPartition(tree);
    auto visible = scene->EmplaceChild<SceneNode>("VisibleSpanning");
    auto culled = scene->EmplaceChild<SceneNode>("CulledSpanning");
    auto distant = scene->EmplaceChild<SceneNode>("Distant");
    tree->AddNode(visible, Box(glm::vec3(0), glm::vec3(20)));
    tree->AddNode(culled, Box(glm::vec3(0, 50, 0), glm::vec3(10)));
    tree->AddNode(distant, Box(glm::vec3(-60, 0, -60), glm::vec3(5)));
    ASSERT_EQ(tree->GetQuadrants().size(), 4u);

    const auto offset = StartProfilerLogCapture();
    SceneProfiler::Begin(*scene);
    SceneProfiler::BeginQuery("Unique culling");
    HashSet<SceneNode*> results;
    results.emplace(visible.get());
    tree->Query(MakeTestFrustum(glm::vec3(10, -10, 10), glm::vec3(30, 10, 30)), results);
    SceneProfiler::EndQuery();
    SceneProfiler::EndAndReport();

    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results.contains(visible.get()));
    const auto report = LogDispatcher::Instance().Message().substr(offset);
    EXPECT_NE(report.find("[Unique culling] numPartitionCulled=3 numNodeCulled=2"), std::string::npos);
}

TEST_F(QuadtreeTest, ProfilerCountsEntireTreeWhenRootIsRejected)
{
    auto tree = NewRef<Quadtree>(1, 1, Box(glm::vec3(0), glm::vec3(100)));
    scene->SetPartition(tree);
    auto a = scene->EmplaceChild<SceneNode>("A");
    auto b = scene->EmplaceChild<SceneNode>("B");
    tree->AddNode(a, Box(glm::vec3(0), glm::vec3(10)));
    tree->AddNode(b, Box(glm::vec3(50, 0, 50), glm::vec3(5)));
    ASSERT_EQ(tree->GetQuadrants().size(), 4u);

    const auto offset = StartProfilerLogCapture();
    SceneProfiler::Begin(*scene);
    SceneProfiler::BeginQuery("Root rejected");
    HashSet<SceneNode*> results;
    tree->Query(Box(glm::vec3(200), glm::vec3(5)), results);
    SceneProfiler::EndQuery();
    SceneProfiler::EndAndReport();

    EXPECT_TRUE(results.empty());
    const auto report = LogDispatcher::Instance().Message().substr(offset);
    EXPECT_NE(report.find("[Root rejected] numPartitionCulled=5 numNodeCulled=2"), std::string::npos);
}

TEST_F(QuadtreeTest, ProfilerHandlesEmptyDefaultPartitionAndNoPartition)
{
    const auto offset = StartProfilerLogCapture();
    SceneProfiler::Begin(*scene);
    SceneProfiler::EndAndReport();
    scene->SetPartition(nullptr);
    SceneProfiler::Begin(*scene);
    SceneProfiler::EndAndReport();
    const auto report = LogDispatcher::Instance().Message().substr(offset);
    EXPECT_NE(report.find("numNode=0 numMeshes=0 numPartitions=1"), std::string::npos);
    EXPECT_NE(report.find("numNode=0 numMeshes=0 numPartitions=0"), std::string::npos);
}

TEST_F(QuadtreeTest, ProfilerReportsDefaultPartitionCulling)
{
    auto visible = scene->EmplaceChild<SceneNode>("Visible");
    auto culled = scene->EmplaceChild<SceneNode>("Culled");
    auto mesh = NewRef<Mesh>("Bounds");
    mesh->SetBox(Box(glm::vec3(0), glm::vec3(1)));
    mesh->SetSphere(Sphere(glm::vec3(0), 1.0f));
    visible->AddComponent<MeshComponent>()->SetMesh(mesh);
    culled->AddComponent<MeshComponent>()->SetMesh(mesh);
    culled->SetPosition(glm::vec3(20, 0, 0));

    const auto offset = StartProfilerLogCapture();
    SceneProfiler::Begin(*scene);
    SceneProfiler::BeginQuery("Default partition");
    HashSet<SceneNode*> results;
    scene->GetPartition()->Query(Box(glm::vec3(0), glm::vec3(5)), results);
    SceneProfiler::EndQuery();
    SceneProfiler::EndAndReport();

    ASSERT_EQ(results.size(), 1u);
    EXPECT_TRUE(results.contains(visible.get()));
    const auto report = LogDispatcher::Instance().Message().substr(offset);
    EXPECT_NE(report.find("numNode=2 numMeshes=2 numPartitions=1"), std::string::npos);
    EXPECT_NE(report.find("[Default partition] numPartitionCulled=0 numNodeCulled=1"), std::string::npos);
}
#endif
