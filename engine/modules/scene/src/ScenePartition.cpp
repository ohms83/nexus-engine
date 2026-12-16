#include "nexus/scene/ScenePartition.h"
#include "nexus/scene/SceneProfiler.h"
#include "nexus/scene/component/MeshComponent.h"
#include "nexus/math/Matrix.h"
#include "nexus/geom/Intersect.h"

#include <algorithm>
#include <limits>

USING_NAMESPACE_NXS;

Set<SceneNode*> PartitionEntry::GetAllNodes() const
{
    Set<SceneNode*> nodes;
    if (auto nodeRef = node.lock()) nodes.emplace(nodeRef.get());
    return nodes;
}

Set<SceneNode*> DefaultScenePartition::GetAllNodes() const
{
    Set<SceneNode*> nodes;
    for (const auto& entry : m_nodes)
    {
        if (auto node = entry.node.lock()) nodes.emplace(node.get());
    }
    return nodes;
}

void DefaultScenePartition::UpdateBound(Ref<SceneNode>)
{
    ComputeBound();
}

void DefaultScenePartition::ComputeBound()
{
    glm::vec3 boundsMin(std::numeric_limits<float>::max());
    glm::vec3 boundsMax(std::numeric_limits<float>::lowest());
    m_bound = Box();
    bool hasBound = false;
    for (auto& entry : m_nodes)
    {
        auto node = entry.node.lock();
        if (!node) continue;
        auto meshComp = node->GetComponent<MeshComponent>();
        if (!meshComp) continue;
        auto mesh = meshComp->GetMesh();
        if (!mesh) continue;

        const glm::mat4 modelMatrix = Matrix::ExpandAffine(node->GetGlobalAffineTransform());
        const glm::vec3 center = glm::vec3(modelMatrix * glm::vec4(mesh->GetSphere().center, 1.0f));
        const float maxScale = std::max({
            glm::length(glm::vec3(modelMatrix[0])),
            glm::length(glm::vec3(modelMatrix[1])),
            glm::length(glm::vec3(modelMatrix[2]))});
        const float radius = std::max(mesh->GetSphere().radius * maxScale, 0.0f);
        boundsMin = glm::min(boundsMin, center - radius);
        boundsMax = glm::max(boundsMax, center + radius);
        hasBound = true;
    }
    if (!hasBound) {
        m_bound = Box();
        return;
    }
    m_bound.center = (boundsMin + boundsMax) * 0.5f;
    m_bound.extent = (boundsMax - boundsMin) * 0.5f;
}

void DefaultScenePartition::AddNode(Ref<SceneNode> node, const Box& bound)
{
    if (!node) return;
    for (auto& entry : m_nodes) {
        if (entry.Id() == node->GetId()) {
            entry.bound = bound;
            UpdateBound(node);
            return;
        }
    }
    m_nodes.push_back({node, bound});
    UpdateBound(node);
}

void DefaultScenePartition::UpdateNode(Identifier id, const Box& bound)
{
    for (auto& entry : m_nodes)
    {
        if (entry.Id() == id) {
            entry.bound = bound;
            UpdateBound(entry.node.lock());
            return;
        }
    }
}

void DefaultScenePartition::RemoveNode(Identifier id)
{
    m_nodes.erase(std::remove_if(m_nodes.begin(), m_nodes.end(), [id](const PartitionEntry& e){ return e.Id() == id; }), m_nodes.end());
    ComputeBound();
}

void DefaultScenePartition::RemoveAllNodes()
{
    m_nodes.clear();
    m_bound = Box();
}

void DefaultScenePartition::Query(const Frustum& frustum, HashSet<SceneNode*>& nodes, QueryInfo* info) const
{
    for (auto& entry : m_nodes)
    {
        if (auto node = entry.node.lock())
        {
            Geom::IntersectResult intersection{};
            if (!node->IsActive()) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }
            
            bool intersect = info ? Geom::IsIntersect(node->GetBoundingBox(), frustum, &intersection) :
                Geom::IsIntersect(node->GetBoundingBox(), frustum);
            if (!intersect) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }

            nodes.emplace(node.get());
            if (info) info->emplace(node->GetId(), intersection);
        }
    }
}

void DefaultScenePartition::Query(const Sphere& sphere, HashSet<SceneNode*>& nodes, QueryInfo* info) const
{
    for (auto& entry : m_nodes)
    {
        if (auto node = entry.node.lock())
        {
            Geom::IntersectResult intersection{};
            if (!node->IsActive()) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }
            
            bool intersect = info ? Geom::IsIntersect(node->GetBoundingBox(), sphere, &intersection) :
                Geom::IsIntersect(node->GetBoundingBox(), sphere);
            if (!intersect) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }

            nodes.emplace(node.get());
            if (info) info->emplace(node->GetId(), intersection);
        }
    }
}

void DefaultScenePartition::Query(const Box& box, HashSet<SceneNode*>& nodes, QueryInfo* info) const
{
    for (auto& entry : m_nodes)
    {
        if (auto node = entry.node.lock())
        {
            Geom::IntersectResult intersection{};
            if (!node->IsActive()) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }
            
            bool intersect = info ? Geom::IsIntersect(node->GetBoundingBox(), box, &intersection) :
                Geom::IsIntersect(node->GetBoundingBox(), box);
            if (!intersect) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }

            nodes.emplace(node.get());
            if (info) info->emplace(node->GetId(), intersection);
        }
    }
}

void DefaultScenePartition::Query(const Ray& ray, HashSet<SceneNode*>& nodes, QueryInfo* info) const
{
    for (auto& entry : m_nodes)
    {
        if (auto node = entry.node.lock())
        {
            Geom::IntersectResult intersection{};
            if (!node->IsActive()) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }
            
            bool intersect = info ? Geom::IsIntersect(node->GetBoundingBox(), ray, &intersection) :
                Geom::IsIntersect(node->GetBoundingBox(), ray);
            if (!intersect) {
                SceneProfiler::RecordNodeCulled(*node);
                continue;
            }

            nodes.emplace(node.get());
            if (info) info->emplace(node->GetId(), intersection);
        }
    }
}

void DefaultScenePartition::GetAllSceneNodes(Array<SceneNode*>& results) const
{
    for (auto& entry : m_nodes)
    {
        if (auto n = entry.node.lock()) {
            results.push_back(n.get());
        }
    }
}