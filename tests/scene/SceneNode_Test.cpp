#include "gtest/gtest.h"
#include "nexus/Nexus.h"
#include "nexus/scene/system/SceneNodeTransformSystem.h"
#include <random>

USING_NAMESPACE_NXS;

class SceneNodeTest : public ::testing::Test {
protected:
    Ref<Scene> scene;

    void SetUp() override {
        scene = NewRef<Scene>("Test Scene");
    }

    void TearDown() override {
        scene.reset();
    }
};

class TransformCacheProbe : public SceneNode
{
public:
    using SceneNode::SceneNode;
    bool IsGlobalTransformDirty() const { return m_globalTransformDirty; }
};

class SceneNodeScriptProbe : public Script
{
public:
    IMPLEMENT_REFLECTION(SceneNodeScriptProbe, Script);

    VariantData Serialize() const override { return VariantData::Map(); }
    bool Deserialize(const VariantData&) override { return true; }
};

class OtherSceneNodeScriptProbe : public SceneNodeScriptProbe
{
public:
    IMPLEMENT_REFLECTION(OtherSceneNodeScriptProbe, SceneNodeScriptProbe);
};

class DerivedSceneNodeProbe : public SceneNode
{
public:
    using SceneNode::SceneNode;
};

TEST_F(SceneNodeTest, AddNode)
{
    // The specified node shouldn't have already existed before adding.
    const std::string name = "Test Node";
    auto emptyNode = scene->FindNodeWithName(name);
    EXPECT_EQ(emptyNode, nullptr);

    auto node = scene->EmplaceChild<SceneNode>(name);
    EXPECT_NE(node, nullptr);
    EXPECT_EQ(node->GetName(), name);
}

TEST_F(SceneNodeTest, RemoveNode)
{
    const std::string name = "Test Node";

    auto node = scene->EmplaceChild<SceneNode>(name);
    EXPECT_NE(node, nullptr);
    EXPECT_EQ(node->GetName(), name);
    EXPECT_NE(scene->FindNodeWithName(name), nullptr);

    scene->RemoveChild(node);
    EXPECT_EQ(scene->FindNodeWithName(name), nullptr);
}

TEST_F(SceneNodeTest, RemoveChild_ReparentsDescendantsByDefault)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");

    parent->RemoveChild(child);

    EXPECT_EQ(child->GetParent(), nullptr);
    EXPECT_EQ(child->GetNumChildren(), 0u);
    EXPECT_EQ(parent->FindNodeWithName("Child"), nullptr);
    EXPECT_EQ(parent->FindNodeWithName("Grandchild"), grandchild);
    EXPECT_EQ(grandchild->GetParent(), parent);
}

TEST_F(SceneNodeTest, RemoveChild_KeepsDescendantsWithDetachedNodeWhenNotReparenting)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");

    parent->RemoveChild(child, false);

    EXPECT_EQ(child->GetParent(), nullptr);
    EXPECT_EQ(parent->GetNumChildren(), 0u);
    EXPECT_EQ(parent->FindNodeWithName("Child"), nullptr);
    EXPECT_EQ(parent->FindNodeWithName("Grandchild"), nullptr);
    EXPECT_EQ(child->GetNumChildren(), 1u);
    EXPECT_EQ(child->FindNodeWithName("Grandchild"), grandchild);
    EXPECT_EQ(grandchild->GetParent(), child);
}

// Testing for a bug where removing a scene node will have side effects on the others
// due to dangling references.
TEST_F(SceneNodeTest, DanglingReferences)
{
    const auto name1 = "Node 1";
    const auto name2 = "Node 2";

    auto registry = NewRef<entt::registry>();
    auto node1 = NewRef<SceneNode>(registry, name1);
    auto node2 = NewRef<SceneNode>(registry, name2);
    
    EXPECT_NE(node1, node2);
    EXPECT_NE(node1->GetName(), node2->GetName());
    EXPECT_EQ(node1->GetName(), name1);
    EXPECT_EQ(node2->GetName(), name2);

    node1.reset();
    EXPECT_EQ(node1, nullptr);
    EXPECT_EQ(node2->GetName(), name2);
}

TEST_F(SceneNodeTest, SetName)
{
    auto node = scene->EmplaceChild<SceneNode>("Original Name");
    EXPECT_EQ(node->GetName(), "Original Name");

    node->SetName("New Name");
    EXPECT_EQ(node->GetName(), "New Name");
}

TEST_F(SceneNodeTest, SortingScriptsByPriority)
{
    auto node = scene->EmplaceChild<SceneNode>("Script Node");
    auto probe0 = NewRef<SceneNodeScriptProbe>();
    auto probe1 = NewRef<SceneNodeScriptProbe>();
    auto probe2 = NewRef<SceneNodeScriptProbe>();
    probe0->SetPriority(0);
    probe1->SetPriority(2);
    probe2->SetPriority(1);
    node->AddScript(probe2);
    node->AddScript(probe0);
    node->AddScript(probe1);
    
    EXPECT_EQ(node->GetScripts().front(), probe1);
    EXPECT_EQ(node->GetScripts().back(), probe0);
}

TEST_F(SceneNodeTest, FindScriptOfTypeByName)
{
    auto node = scene->EmplaceChild<SceneNode>("Script Node");
    auto probe = NewRef<SceneNodeScriptProbe>();
    auto other = NewRef<OtherSceneNodeScriptProbe>();
    node->AddScript(probe);
    node->AddScript(other);

    EXPECT_EQ(node->FindScriptOfType("SceneNodeScriptProbe"), probe);
    EXPECT_EQ(node->FindScriptOfType("OtherSceneNodeScriptProbe"), other);
    EXPECT_EQ(node->FindScriptOfType("MissingScriptProbe"), nullptr);
}

TEST_F(SceneNodeTest, FindScriptOfTypeByTemplateType)
{
    auto node = scene->EmplaceChild<SceneNode>("Script Node");
    auto probe = NewRef<SceneNodeScriptProbe>();
    node->AddScript(probe);

    EXPECT_EQ(node->FindScriptOfType<SceneNodeScriptProbe>(), probe);

    node->RemoveScript(probe);
    auto other = NewRef<OtherSceneNodeScriptProbe>();
    node->AddScript(other);

    EXPECT_EQ(node->FindScriptOfType<SceneNodeScriptProbe>(), other);
    EXPECT_EQ(node->FindScriptOfType<OtherSceneNodeScriptProbe>(), other);

    node->RemoveScript(other);
    EXPECT_EQ(node->FindScriptOfType<OtherSceneNodeScriptProbe>(), nullptr);
}

TEST_F(SceneNodeTest, ActivateDeactivate)
{
    auto node = scene->EmplaceChild<SceneNode>("Test Node");
    EXPECT_TRUE(node->IsActive());

    node->Activate(false);
    EXPECT_FALSE(node->IsActive());

    node->Activate(true);
    EXPECT_TRUE(node->IsActive());
}

TEST_F(SceneNodeTest, ActiveStateIncludesAncestorsAndPreservesLocalState)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");

    parent->Activate(false);
    EXPECT_FALSE(child->IsActive());
    EXPECT_FALSE(grandchild->IsActive());

    child->Activate(false);
    parent->Activate(true);
    EXPECT_FALSE(child->IsActive());
    EXPECT_FALSE(grandchild->IsActive());

    parent->Activate(false);
    child->Activate(true);
    EXPECT_FALSE(child->IsActive());
    parent->Activate(true);
    EXPECT_TRUE(child->IsActive());
    EXPECT_TRUE(grandchild->IsActive());

    parent->Activate(false);
    child->RemoveFromParent(false);
    EXPECT_TRUE(child->IsActive());
    EXPECT_TRUE(grandchild->IsActive());
}

TEST_F(SceneNodeTest, SerializesLocalActiveStateUnderInactiveParent)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    parent->Activate(false);

    auto data = child->Serialize();
    child->Activate(false);
    ASSERT_TRUE(child->Deserialize(data));
    EXPECT_FALSE(child->IsActive());
    parent->Activate(true);
    EXPECT_TRUE(child->IsActive());
}

TEST_F(SceneNodeTest, DeserializesLegacyComponentActiveState)
{
    SceneNodeComponent::Register();
    auto node = scene->EmplaceChild<SceneNode>("Node");
    auto data = node->Serialize();
    data.GetMap().erase("active");
    for (auto& component : data["components"].GetArray())
    {
        if (component["__class__"].GetString() == "SceneNodeComponent")
        {
            component["active"] = false;
        }
    }

    ASSERT_TRUE(node->Deserialize(data));
    EXPECT_FALSE(node->IsActive());
}

TEST_F(SceneNodeTest, ParentChildRelationship)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");

    EXPECT_EQ(child->GetParent(), parent);
    EXPECT_EQ(parent->GetParent(), PTR_CAST<SceneNode>(scene));

    child->RemoveFromParent();

    EXPECT_EQ(child->GetParent(), nullptr);
    EXPECT_EQ(parent->GetNumChildren(), 0);
}

TEST_F(SceneNodeTest, ParentReferenceDoesNotKeepParentAlive)
{
    auto registry = NewRef<entt::registry>();
    auto parent = NewRef<SceneNode>(registry, "Parent");
    auto child = NewRef<SceneNode>(registry, "Child");
    std::weak_ptr<SceneNode> weakParent = parent;
    parent->AddChild(child);

    parent.reset();

    EXPECT_TRUE(weakParent.expired());
    EXPECT_EQ(child->GetParent(), nullptr);
}

TEST_F(SceneNodeTest, LocalAndGlobalTransformsComposeFromRootToLeaf)
{
    auto parent = scene->EmplaceChild<SceneNode>("Transform Parent");
    parent->SetPosition({2.0f, 0.0f, 0.0f});
    parent->SetOrientation(glm::quat(glm::radians(glm::vec3(0.0f, 90.0f, 0.0f))));
    parent->SetScale({2.0f, 2.0f, 2.0f});

    auto child = parent->EmplaceChild<SceneNode>("Transform Child");
    child->SetPosition({1.0f, 0.0f, 0.0f});
    child->SetScale({0.5f, 1.0f, 1.0f});

    const auto localPosition = child->GetLocalTransform() * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    EXPECT_EQ(glm::vec3(localPosition), glm::vec3(1.0f, 0.0f, 0.0f));

    const auto globalPosition = child->GetGlobalPosition();
    EXPECT_NEAR(globalPosition.x, 2.0f, 0.0001f);
    EXPECT_NEAR(globalPosition.y, 0.0f, 0.0001f);
    EXPECT_NEAR(globalPosition.z, -2.0f, 0.0001f);

    const auto globalScale = child->GetGlobalScale();
    EXPECT_NEAR(globalScale.x, 1.0f, 0.0001f);
    EXPECT_NEAR(globalScale.y, 2.0f, 0.0001f);
    EXPECT_NEAR(globalScale.z, 2.0f, 0.0001f);
}

TEST_F(SceneNodeTest, LocalTransformEnforcesAffineForm)
{
    auto node = scene->EmplaceChild<SceneNode>("Affine Node");
    auto transform = glm::mat4(1.0f);
    transform[0][3] = 2.0f;
    transform[1][3] = -3.0f;
    transform[2][3] = 4.0f;
    transform[3][3] = 5.0f;
    node->SetLocalTransform(transform);

    const auto affineTransform = node->GetLocalTransform();
    EXPECT_EQ(affineTransform[0][3], 0.0f);
    EXPECT_EQ(affineTransform[1][3], 0.0f);
    EXPECT_EQ(affineTransform[2][3], 0.0f);
    EXPECT_EQ(affineTransform[3][3], 1.0f);
}

TEST_F(SceneNodeTest, AffineTransformIsStoredAndSerializedByComponent)
{
    auto node = scene->EmplaceChild<SceneNode>("Affine Node");
    auto child = node->EmplaceChild<SceneNode>("Child");
    child->SetPosition({1.0f, 0.0f, 0.0f});
    EXPECT_EQ(child->GetGlobalPosition(), glm::vec3(1.0f, 0.0f, 0.0f));

    glm::mat4x3 affine(1.0f);
    affine[0] = {0.0f, 2.0f, 0.0f};
    affine[1] = {-3.0f, 0.5f, 0.0f};
    affine[3] = {4.0f, 5.0f, 6.0f};
    node->SetLocalAffineTransform(affine);
    auto component = node->GetComponent<TransformComponent>();
    EXPECT_EQ(component->GetAffine(), affine);
    EXPECT_EQ(node->GetPosition(), affine[3]);
    EXPECT_TRUE(glm::all(glm::epsilonEqual(node->GetScale(), glm::vec3(2.0f, 3.0f, 1.0f), 0.0001f)));
    const glm::quat rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    EXPECT_NEAR(std::abs(glm::dot(node->GetOrientation(), rotation)), 1.0f, 0.0001f);
    EXPECT_EQ(child->GetGlobalPosition(), glm::vec3(4.0f, 7.0f, 6.0f));

    TransformComponent restored;
    ASSERT_TRUE(restored.Deserialize(component->Serialize()));
    EXPECT_EQ(restored.GetAffine(), affine);
    restored.Translate({1.0f, 0.0f, 0.0f});
    affine[3].x += 1.0f;
    EXPECT_EQ(restored.GetAffine(), affine);
    restored.SetScale({4.0f, 5.0f, 1.0f});
    const auto edited = restored.GetAffine();
    EXPECT_TRUE(glm::all(glm::epsilonEqual(edited[0], glm::vec3(0.0f, 4.0f, 0.0f), 0.0001f)));
    EXPECT_TRUE(glm::all(glm::epsilonEqual(edited[1], glm::vec3(-5.0f, 0.0f, 0.0f), 0.0001f)));
}

TEST_F(SceneNodeTest, SingularAffineTransformIsPreserved)
{
    auto node = scene->EmplaceChild<SceneNode>("Singular");
    glm::mat4x3 affine(1.0f);
    affine[0] = glm::vec3(0.0f);
    affine[3] = {2.0f, 3.0f, 4.0f};
    node->SetLocalAffineTransform(affine);
    EXPECT_EQ(node->GetLocalAffineTransform(), affine);
    EXPECT_EQ(node->GetPosition(), affine[3]);
    EXPECT_EQ(node->GetScale(), glm::vec3(0.0f, 1.0f, 1.0f));
    EXPECT_EQ(node->GetOrientation(), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    TransformComponent restored;
    ASSERT_TRUE(restored.Deserialize(node->GetComponent<TransformComponent>()->Serialize()));
    EXPECT_EQ(restored.GetAffine(), affine);
}

TEST_F(SceneNodeTest, CameraViewMatrixInvertsWorldPositionAndOrientation)
{
    auto camera = scene->EmplaceChild<Camera>("Camera");
    camera->SetPosition({3.0f, -2.0f, 5.0f});
    camera->SetOrientation(glm::quat(glm::radians(glm::vec3(15.0f, 40.0f, -10.0f))));

    const auto worldPosition = camera->GetGlobalPosition();
    const auto worldOrientation = camera->GetGlobalOrientation();
    const auto viewMatrix = camera->GetViewMatrix();
    const auto cameraOrigin = viewMatrix * glm::vec4(worldPosition, 1.0f);
    const auto pointInFront = viewMatrix
        * glm::vec4(worldPosition + worldOrientation * glm::vec3(0.0f, 0.0f, -1.0f), 1.0f);

    EXPECT_NEAR(cameraOrigin.x, 0.0f, 0.0001f);
    EXPECT_NEAR(cameraOrigin.y, 0.0f, 0.0001f);
    EXPECT_NEAR(cameraOrigin.z, 0.0f, 0.0001f);
    EXPECT_NEAR(pointInFront.x, 0.0f, 0.0001f);
    EXPECT_NEAR(pointInFront.y, 0.0f, 0.0001f);
    EXPECT_NEAR(pointInFront.z, -1.0f, 0.0001f);
}

TEST_F(SceneNodeTest, GlobalTransformsIncludeAllAncestors)
{
    const glm::quat parentOrientation(glm::radians(glm::vec3(0.0f, 90.0f, 0.0f)));
    const glm::quat childOrientation(glm::radians(glm::vec3(0.0f, 45.0f, 0.0f)));
    const glm::quat grandchildOrientation(glm::radians(glm::vec3(0.0f, -30.0f, 0.0f)));

    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    parent->SetPosition({5.0f, 0.0f, 0.0f});
    parent->SetOrientation(parentOrientation);
    parent->SetScale({2.0f, 2.0f, 2.0f});

    auto child = parent->EmplaceChild<SceneNode>("Child");
    child->SetPosition({1.0f, 0.0f, 0.0f});
    child->SetOrientation(childOrientation);
    child->SetScale({3.0f, 3.0f, 3.0f});

    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");
    grandchild->SetPosition({0.0f, 0.0f, 1.0f});
    grandchild->SetOrientation(grandchildOrientation);
    grandchild->SetScale({0.5f, 0.5f, 0.5f});

    const auto expectedGlobalTransform =
        parent->GetLocalTransform() * child->GetLocalTransform() * grandchild->GetLocalTransform();
    const auto& globalTransform = grandchild->GetGlobalTransform();
    for (glm::length_t column = 0; column < 4; ++column)
    {
        for (glm::length_t row = 0; row < 4; ++row)
        {
            EXPECT_NEAR(globalTransform[column][row], expectedGlobalTransform[column][row], 0.0001f);
        }
    }

    const auto expectedPosition = glm::vec3(expectedGlobalTransform * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    const auto globalPosition = grandchild->GetGlobalPosition();
    EXPECT_NEAR(globalPosition.x, expectedPosition.x, 0.0001f);
    EXPECT_NEAR(globalPosition.y, expectedPosition.y, 0.0001f);
    EXPECT_NEAR(globalPosition.z, expectedPosition.z, 0.0001f);

    const auto expectedScale = glm::vec3(
        glm::length(glm::vec3(expectedGlobalTransform[0])),
        glm::length(glm::vec3(expectedGlobalTransform[1])),
        glm::length(glm::vec3(expectedGlobalTransform[2])));
    const auto globalScale = grandchild->GetGlobalScale();
    EXPECT_NEAR(globalScale.x, expectedScale.x, 0.0001f);
    EXPECT_NEAR(globalScale.y, expectedScale.y, 0.0001f);
    EXPECT_NEAR(globalScale.z, expectedScale.z, 0.0001f);

    const auto expectedOrientation = parentOrientation * childOrientation * grandchildOrientation;
    const auto globalOrientation = grandchild->GetGlobalOrientation();
    EXPECT_NEAR(std::abs(glm::dot(globalOrientation, expectedOrientation)), 1.0f, 0.0001f);
}

TEST_F(SceneNodeTest, GlobalTransformReflectsAncestorChangesAfterDescendantQuery)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    parent->SetPosition({2.0f, 0.0f, 0.0f});
    auto child = parent->EmplaceChild<SceneNode>("Child");
    child->SetPosition({1.0f, 0.0f, 0.0f});
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");
    grandchild->SetPosition({1.0f, 0.0f, 0.0f});

    const auto initialPosition = grandchild->GetGlobalPosition();
    EXPECT_NEAR(initialPosition.x, 4.0f, 0.0001f);

    parent->SetPosition({10.0f, 0.0f, 0.0f});

    const auto expectedGlobalTransform =
        parent->GetLocalTransform() * child->GetLocalTransform() * grandchild->GetLocalTransform();
    const auto& globalTransform = grandchild->GetGlobalTransform();
    for (glm::length_t column = 0; column < 4; ++column)
    {
        for (glm::length_t row = 0; row < 4; ++row)
        {
            EXPECT_NEAR(globalTransform[column][row], expectedGlobalTransform[column][row], 0.0001f);
        }
    }

    const auto updatedPosition = grandchild->GetGlobalPosition();
    EXPECT_NEAR(updatedPosition.x, 12.0f, 0.0001f);
    EXPECT_NEAR(updatedPosition.y, 0.0f, 0.0001f);
    EXPECT_NEAR(updatedPosition.z, 0.0f, 0.0001f);
}

TEST_F(SceneNodeTest, LocalTransformUsesOnlyComponentsPresentOnNodeType)
{
    auto plainNode = scene->EmplaceChild<SceneNode>("Plain Node");
    EXPECT_EQ(plainNode->GetLocalTransform(), glm::mat4(1.0f));

    auto parent = plainNode->EmplaceChild<SceneNode>("Transformed Parent");
    parent->SetPosition({10.0f, 0.0f, 0.0f});
    parent->SetOrientation(glm::quat(glm::radians(glm::vec3(0.0f, 90.0f, 0.0f))));
    auto light = parent->EmplaceChild<PointLight>("Point Light");
    light->SetPosition({1.0f, 2.0f, 3.0f});
    const auto lightLocalPosition = light->GetLocalTransform() * glm::vec4(0, 0, 0, 1);
    EXPECT_EQ(glm::vec3(lightLocalPosition), glm::vec3(1.0f, 2.0f, 3.0f));
    const auto lightGlobalPosition = light->GetGlobalPosition();
    EXPECT_NEAR(lightGlobalPosition.x, 13.0f, 0.0001f);
    EXPECT_NEAR(lightGlobalPosition.y, 2.0f, 0.0001f);
    EXPECT_NEAR(lightGlobalPosition.z, -1.0f, 0.0001f);

    auto camera = parent->EmplaceChild<Camera>("Camera");
    camera->SetPosition({4.0f, 5.0f, 6.0f});
    const auto cameraLocalPosition = camera->GetLocalTransform() * glm::vec4(0, 0, 0, 1);
    EXPECT_EQ(glm::vec3(cameraLocalPosition), glm::vec3(4.0f, 5.0f, 6.0f));
}

TEST_F(SceneNodeTest, ReparentingAndDetachingUpdatesGlobalTransform)
{
    auto firstParent = scene->EmplaceChild<SceneNode>("First Parent");
    firstParent->SetPosition({10.0f, 0.0f, 0.0f});
    auto secondParent = scene->EmplaceChild<SceneNode>("Second Parent");
    secondParent->SetPosition({20.0f, 0.0f, 0.0f});
    auto child = firstParent->EmplaceChild<SceneNode>("Child");
    child->SetPosition({1.0f, 0.0f, 0.0f});

    EXPECT_NEAR(child->GetGlobalPosition().x, 11.0f, 0.0001f);

    secondParent->AddChild(child);
    EXPECT_EQ(firstParent->GetNumChildren(), 0u);
    EXPECT_NEAR(child->GetGlobalPosition().x, 21.0f, 0.0001f);

    secondParent->RemoveChild(child);
    EXPECT_EQ(child->GetParent(), nullptr);
    EXPECT_NEAR(child->GetGlobalPosition().x, 1.0f, 0.0001f);
}

TEST_F(SceneNodeTest, CachedGlobalTransformsTrackRepeatedAncestorChanges)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    auto sibling = parent->EmplaceChild<SceneNode>("Sibling");
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");
    child->SetPosition({1.0f, 0.0f, 0.0f});
    grandchild->SetPosition({2.0f, 0.0f, 0.0f});

    EXPECT_FLOAT_EQ(grandchild->GetGlobalPosition().x, 3.0f);
    EXPECT_FLOAT_EQ(sibling->GetGlobalPosition().x, 0.0f);
    parent->SetPosition({10.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(grandchild->GetGlobalPosition().x, 13.0f);
    parent->SetPosition({20.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(sibling->GetGlobalPosition().x, 20.0f);
    EXPECT_FLOAT_EQ(grandchild->GetGlobalPosition().x, 23.0f);

    glm::mat4x3 local(1.0f);
    local[3] = {4.0f, 0.0f, 0.0f};
    child->SetLocalAffineTransform(local);
    EXPECT_FLOAT_EQ(grandchild->GetGlobalPosition().x, 26.0f);
}

TEST_F(SceneNodeTest, GlobalTransformCacheIsInvalidatedByAncestorChanges)
{
    auto registry = NewRef<entt::registry>();
    auto parent = NewRef<TransformCacheProbe>(registry, "Parent");
    auto child = NewRef<TransformCacheProbe>(registry, "Child");
    parent->AddChild(child);

    EXPECT_TRUE(child->IsGlobalTransformDirty());
    EXPECT_EQ(child->GetGlobalPosition(), glm::vec3(0.0f));
    EXPECT_FALSE(parent->IsGlobalTransformDirty());
    EXPECT_FALSE(child->IsGlobalTransformDirty());
    EXPECT_EQ(child->GetGlobalPosition(), glm::vec3(0.0f));
    EXPECT_FALSE(child->IsGlobalTransformDirty());

    parent->SetScale({2.0f, 2.0f, 2.0f});
    EXPECT_TRUE(parent->IsGlobalTransformDirty());
    EXPECT_TRUE(child->IsGlobalTransformDirty());
    EXPECT_EQ(child->GetGlobalPosition(), glm::vec3(0.0f));
    EXPECT_FALSE(parent->IsGlobalTransformDirty());
    EXPECT_FALSE(child->IsGlobalTransformDirty());
}

TEST_F(SceneNodeTest, CachedGlobalTransformUpdatesWhenParentIsDestroyed)
{
    auto registry = NewRef<entt::registry>();
    auto parent = NewRef<SceneNode>(registry, "Parent");
    auto child = NewRef<SceneNode>(registry, "Child");
    parent->SetPosition({10.0f, 0.0f, 0.0f});
    child->SetPosition({2.0f, 0.0f, 0.0f});
    parent->AddChild(child);

    EXPECT_FLOAT_EQ(child->GetGlobalPosition().x, 12.0f);
    parent.reset();
    EXPECT_FLOAT_EQ(child->GetGlobalPosition().x, 2.0f);
}

TEST_F(SceneNodeTest, DirectComponentChangesInvalidateDescendants)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    child->SetPosition({2.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(child->GetGlobalPosition().x, 2.0f);

    parent->GetComponent<TransformComponent>()->SetPosition({5.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(child->GetGlobalPosition().x, 7.0f);
}

TEST_F(SceneNodeTest, ComponentUpdatesSurviveOtherNodesBeingDestroyed)
{
    auto registry = NewRef<entt::registry>();
    auto first = NewRef<SceneNode>(registry);
    auto parent = NewRef<SceneNode>(registry);
    auto child = NewRef<SceneNode>(registry);
    parent->AddChild(child);
    child->SetPosition({2.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(child->GetGlobalPosition().x, 2.0f);
    first.reset();
    parent->GetComponent<TransformComponent>()->Translate({3.0f, 0.0f, 0.0f});
    EXPECT_FLOAT_EQ(child->GetGlobalPosition().x, 5.0f);
}

TEST_F(SceneNodeTest, SimulationUpdatesCachedTransforms)
{
    auto parent = scene->EmplaceChild<SceneNode>("Moving");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    child->SetPosition({1.0f, 0.0f, 0.0f});
    auto move = parent->AddComponent<MoveComponent>();
    move->direction = {1.0f, 0.0f, 0.0f};
    move->speed = 2.0f;
    auto turning = parent->AddComponent<TurningComponent>();
    turning->degree = 90.0f;
    EXPECT_EQ(child->GetGlobalPosition(), glm::vec3(1.0f, 0.0f, 0.0f));

    MoveNode(*scene->GetRegistry(), 1.0f);
    RotateNode(*scene->GetRegistry(), 1.0f);
    const auto position = child->GetGlobalPosition();
    EXPECT_NEAR(position.x, 2.0f, 0.0001f);
    EXPECT_NEAR(position.z, -1.0f, 0.0001f);
}

TEST_F(SceneNodeTest, GetAllChildren)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child1 = parent->EmplaceChild<SceneNode>("Child1");
    auto child2 = parent->EmplaceChild<SceneNode>("Child2");

    SceneNode::ChildList children;
    parent->GetAllChildren(children);

    EXPECT_EQ(children, (SceneNode::ChildList{child1, child2}));
}

TEST_F(SceneNodeTest, GetAllDescendants)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child1 = parent->EmplaceChild<SceneNode>("Child1");
    auto grandchild = child1->EmplaceChild<SceneNode>("Grandchild");
    auto child2 = parent->EmplaceChild<SceneNode>("Child2");

    SceneNode::ChildList descendants;
    parent->GetAllDescendants(descendants, true); // parentFirst

    EXPECT_EQ(descendants, (SceneNode::ChildList{child1, grandchild, child2}));

    descendants.clear();
    parent->GetAllDescendants(descendants, false); // childFirst

    EXPECT_EQ(descendants, (SceneNode::ChildList{grandchild, child1, child2}));
}

TEST_F(SceneNodeTest, VisitDescendantsVisitsDepthFirstParentFirst)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child1 = parent->EmplaceChild<SceneNode>("Child1");
    auto grandchild = child1->EmplaceChild<SceneNode>("Grandchild");
    auto child2 = parent->EmplaceChild<SceneNode>("Child2");
    SceneNode::ChildList visited;

    parent->VisitDescendants([&visited](SceneNode& node) {
        visited.push_back(node.GetSelf());
    });

    EXPECT_EQ(visited, (SceneNode::ChildList{child1, grandchild, child2}));
}

TEST_F(SceneNodeTest, VisitAncestorsVisitsNearestFirstAndExcludesSelf)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");
    SceneNode::ChildList visited;

    grandchild->VisitAncestors([&visited](SceneNode& node) {
        visited.push_back(node.GetSelf());
    });

    EXPECT_EQ(visited, (SceneNode::ChildList{child, parent, scene}));
}

TEST_F(SceneNodeTest, GetAllAncestorsClearsOutputAndReturnsNearestFirst)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto child = parent->EmplaceChild<SceneNode>("Child");
    auto grandchild = child->EmplaceChild<SceneNode>("Grandchild");
    SceneNode::ChildList ancestors{grandchild};

    const auto ancestorCount = grandchild->GetAllAncestors(ancestors);

    EXPECT_EQ(ancestorCount, 3u);
    EXPECT_EQ(ancestors, (SceneNode::ChildList{child, parent, scene}));
}

TEST_F(SceneNodeTest, GetAllDescendantsOfTypeReturnsOrderedMatches)
{
    auto first = scene->EmplaceChild<SceneNode>("First");
    auto plain = first->EmplaceChild<SceneNode>("Plain");
    auto nested = plain->EmplaceChild<SceneNode>("Nested");
    auto second = scene->EmplaceChild<SceneNode>("Second");

    const auto parentFirst = scene->GetAllDescendantsOfType<SceneNode>(true);
    ASSERT_EQ(parentFirst.size(), 4u);
    EXPECT_EQ(parentFirst[0], first.get());
    EXPECT_EQ(parentFirst[1], plain.get());
    EXPECT_EQ(parentFirst[2], nested.get());
    EXPECT_EQ(parentFirst[3], second.get());

    const auto childFirst = scene->GetAllDescendantsOfType<SceneNode>(false);
    ASSERT_EQ(childFirst.size(), 4u);
    EXPECT_EQ(childFirst[0], nested.get());
    EXPECT_EQ(childFirst[1], plain.get());
    EXPECT_EQ(childFirst[2], first.get());
    EXPECT_EQ(childFirst[3], second.get());
}

TEST_F(SceneNodeTest, GetAllDescendantsOfTypeFiltersAndPreservesTraversalOrder)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    auto ordinaryChild = parent->EmplaceChild<SceneNode>("Ordinary");
    auto firstDerived = ordinaryChild->EmplaceChild<DerivedSceneNodeProbe>("First Derived");
    auto nestedDerived = firstDerived->EmplaceChild<DerivedSceneNodeProbe>("Nested Derived");
    auto secondDerived = parent->EmplaceChild<DerivedSceneNodeProbe>("Second Derived");

    const auto parentFirst = parent->GetAllDescendantsOfType<DerivedSceneNodeProbe>(true);
    ASSERT_EQ(parentFirst.size(), 3u);
    EXPECT_EQ(parentFirst[0], firstDerived.get());
    EXPECT_EQ(parentFirst[1], nestedDerived.get());
    EXPECT_EQ(parentFirst[2], secondDerived.get());

    const auto childFirst = parent->GetAllDescendantsOfType<DerivedSceneNodeProbe>(false);
    ASSERT_EQ(childFirst.size(), 3u);
    EXPECT_EQ(childFirst[0], nestedDerived.get());
    EXPECT_EQ(childFirst[1], firstDerived.get());
    EXPECT_EQ(childFirst[2], secondDerived.get());
}

TEST_F(SceneNodeTest, FindNodeById)
{
    auto node = scene->EmplaceChild<SceneNode>("Test Node");
    auto found = scene->FindChild(node->GetId(), true);
    EXPECT_EQ(found, node);
}

TEST_F(SceneNodeTest, FindNodeByIdStatic)
{
    auto node = scene->EmplaceChild<SceneNode>("Test Node");
    auto found = SceneNode::FindNode(node->GetId());
    EXPECT_EQ(found, node.get());
    EXPECT_EQ(SceneNode::FindNode(Identifier{}), nullptr);
}

TEST_F(SceneNodeTest, CheckActiveNode)
{
    auto node = scene->EmplaceChild<SceneNode>("Test Node");
    node->Activate(true);
    EXPECT_EQ(SceneNode::IsNodeActive(node->GetId()), true);
    node->Activate(false);
    EXPECT_EQ(SceneNode::IsNodeActive(node->GetId()), false);
    // Unregistered node should return false
    EXPECT_EQ(SceneNode::IsNodeActive(Identifier{}), false);
}

TEST_F(SceneNodeTest, RemoveAllChildren)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    parent->EmplaceChild<SceneNode>("Child1");
    parent->EmplaceChild<SceneNode>("Child2");

    EXPECT_EQ(parent->GetNumChildren(), 2);

    parent->RemoveAllChildren();

    EXPECT_EQ(parent->GetNumChildren(), 0);
}

TEST_F(SceneNodeTest, HasChildAndGetNumChildren)
{
    auto parent = scene->EmplaceChild<SceneNode>("Parent");
    EXPECT_FALSE(parent->HasChild());
    EXPECT_EQ(parent->GetNumChildren(), 0);

    auto child = parent->EmplaceChild<SceneNode>("Child");
    EXPECT_TRUE(parent->HasChild());
    EXPECT_EQ(parent->GetNumChildren(), 1);

    parent->RemoveAllChildren();

    EXPECT_FALSE(parent->HasChild());
    EXPECT_EQ(parent->GetNumChildren(), 0);
}