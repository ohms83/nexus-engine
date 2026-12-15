#include "nexus/scene/Scene.h"
#include "nexus/scene/component/LightComponent.h"
#include "nexus/scene/system/SceneNodeTransformSystem.h"

#include "nexus/debug/LogDispatcher.h"
#include "nexus/graphics/RenderSystem.h"
#include "nexus/geom/Intersect.h"

#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

DEFINE_LOG(Scene);

Scene::Scene(const std::string& name)
    : SceneNode(NewRef<entt::registry>(), name)
{
    AddSimulation(MoveNode);
    AddSimulation(RotateNode);

    AddComponent<AmbientLightComponent>();

    m_partition = NewRef<DefaultScenePartition>();
}

Scene::~Scene()
{
    m_children.clear();
    m_simulations.clear();
}

void Scene::AddChild(Ref<SceneNode> child)
{
    Base::AddChild(child);

    if (m_partition) {
        m_partition->AddNode(child, child->GetBoundingBox());
        child->VisitDescendants([&](SceneNode& descendant) {
            m_partition->AddNode(descendant.GetSelf(), descendant.GetBoundingBox());
        });
    }
}

void Scene::RemoveChild(Ref<SceneNode> child, bool reparentDescendants)
{
    Base::RemoveChild(child, reparentDescendants);

    if (m_partition && child) {
        m_partition->RemoveNode(child->GetId());
        if (!reparentDescendants) {
            child->VisitDescendants([&](SceneNode& descendant) {
                m_partition->RemoveNode(descendant.GetId());
            });
        }
    }
}

void Scene::Render(RenderSystem &renderSystem) const
{
    ZoneScopedN("Scene_Render");
    if (m_renderer) m_renderer->Render(renderSystem, *this);
}

void Scene::SetRenderer(Ref<SceneRenderer> renderer)
{
    if (renderer && !renderer->IsInit()) {
        LOG_ERROR(LogScene, "Scene renderer hasn't yet been initialized!");
        return;
    }
    m_renderer = std::move(renderer);
}

void Scene::SetPartition(Ref<IScenePartition> partition)
{
    if (m_partition) {
        m_partition->RemoveAllNodes();
    }

    m_partition = partition;
    if (m_partition) {
        VisitDescendants([&](SceneNode& descendant) {
            m_partition->AddNode(descendant.GetSelf(), descendant.GetBoundingBox());
        });
    }
}

void Scene::RefreshPartition()
{
    if (!m_partition) return;

    m_partition->RemoveAllNodes();
    VisitDescendants([&](SceneNode& descendant) {
        m_partition->AddNode(descendant.GetSelf(), descendant.GetBoundingBox());
    });
}

HashSet<SceneNode*> Scene::Pick(const Ray &ray, HashMap<Identifier, Geom::IntersectResult>* info)
{
    HashSet<SceneNode*> results;
    if (m_partition) m_partition->Query(ray, results, info);
    return results;
}

SceneNode* Scene::PickCloset(const Ray& ray, Geom::IntersectResult* info)
{
    HashMap<Identifier, Geom::IntersectResult> queryInfo;
    auto results = Pick(ray, &queryInfo);
    if (results.empty()) return nullptr;
    
    Identifier closetNode;
    float closetDist = std::numeric_limits<float>::max();
    const auto& origin = ray.origin;
    for (auto info : queryInfo)
    {
        if (closetDist > info.second.distance) {
            closetNode = info.first;
            closetDist = info.second.distance;
        }
    }
    return SceneNode::FindNode(closetNode);
}

Color3F &Scene::Ambient()
{
    return GetComponent<AmbientLightComponent>()->color;
}

const Color3F& Scene::Ambient() const
{
    return GetComponent<AmbientLightComponent>()->color;
}
