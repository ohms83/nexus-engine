#include "nexus/scene/ScenePartition.h"

#include <limits>

USING_NAMESPACE_NXS;

DefaultScenePartition::DefaultScenePartition()
{
    const float halfMax = std::numeric_limits<float>::max() * 0.5f;
    m_bound = Box( {0,0,0}, {halfMax, halfMax, halfMax} );
}

void DefaultScenePartition::AddNode(Ref<SceneNode> node, const Box& bound)
{
    m_nodes.push_back({node, bound});
}

void DefaultScenePartition::UpdateNode(Identifier id, const Box& bound)
{
    for (auto& entry : m_nodes)
    {
        if (entry.Id() == id) {
            entry.bound = bound;
        }
    }
}

void DefaultScenePartition::RemoveNode(Identifier id)
{
    m_nodes.erase(std::remove_if(m_nodes.begin(), m_nodes.end(), [id](const PartitionEntry& e){ return e.Id() == id; }), m_nodes.end());
}

void DefaultScenePartition::RemoveAllNodes()
{
    m_nodes.clear();
}

void DefaultScenePartition::Query(const Frustum& frustum, Array<SceneNode*>& results) const
{
    for (auto& entry : m_nodes)
    {
        results.push_back(entry.node.lock().get());
    }
}

void DefaultScenePartition::Query(const Sphere& sphere, Array<SceneNode*>& results) const
{
    for (auto& entry : m_nodes)
    {
        results.push_back(entry.node.lock().get());
    }
}

void DefaultScenePartition::Query(const Box& box, Array<SceneNode*>& results) const
{
    for (auto& entry : m_nodes)
    {
        results.push_back(entry.node.lock().get());
    }
}