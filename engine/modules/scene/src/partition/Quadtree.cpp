#include "nexus/scene/partition/Quadtree.h"
#include "nexus/scene/SceneNode.h"
#include "nexus/geom/Intersect.h"
#include "nexus/scene/SceneProfiler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

Set<SceneNode*> Quadtree::TreeNode::GetAllNodes() const
{
    Set<SceneNode*> nodes;
    Traverse([&nodes](const IPartitionArea& part) {
        const auto& treeNode = D_CAST<const Quadtree::TreeNode&>(part);
        for (const auto& leaf : treeNode.nodeList) {
            if (auto nodeShared = leaf.node.lock()) nodes.emplace(nodeShared.get());
        }
        return true;
    });
    return nodes;
}

Quadtree::Quadtree(uint32_t maxDepth, uint32_t partitionSize, const Box& worldBound)
    : m_bound(worldBound)
    , m_maxDepth(maxDepth)
    , m_partitionSize(partitionSize)
{
    size_t totalNodes = 1;
    size_t levelNodes = 1;
    for (uint32_t d = 0; d < m_maxDepth; ++d)
    {
        levelNodes *= 4;
        totalNodes += levelNodes;
    }

    m_tree.resize(totalNodes);
    m_tree[0].create = true;
    m_tree[0].depth = 0;
    m_tree[0].quadrant = Quadrant::None;
    m_tree[0].bound = worldBound;
    m_tree[0].nodeList.reserve(m_partitionSize);
}

void Quadtree::AddNode(Ref<SceneNode> node, const Box& bound)
{
    ZoneScopedN("Quadtree_AddNode");
    if (!node || !IsOverlap(bound)) return;
    if (m_tree.empty()) return;

    const auto id = node->GetId();

    std::array<uint32_t, 128> stack;
    int top = 0;
    stack[top++] = 0;

    while (top > 0)
    {
        uint32_t currIndex = stack[--top];
        auto& curr = m_tree[currIndex];

        if (!curr.quadrants.empty())
        {
            uint32_t firstChild = 4 * currIndex + 1;
            for (uint32_t q = 0; q < 4; ++q)
            {
                uint32_t childIndex = firstChild + q;
                if (childIndex < m_tree.size() && m_tree[childIndex].create)
                {
                    if (Geom::IsIntersect(m_tree[childIndex].bound, bound))
                    {
                        stack[top++] = childIndex;
                    }
                }
            }
        }
        else
        {
            auto it = std::ranges::find_if(curr.nodeList, [id](const LeafNode& n) {
                return n.Id() == id;
            });
            if (it != curr.nodeList.end())
            {
                it->bound = bound;
                continue;
            }

            curr.nodeList.emplace_back(LeafNode {
                node,
                bound
            });

            if (curr.depth < static_cast<int32_t>(m_maxDepth) && curr.nodeList.size() > m_partitionSize)
            {
                Subdivide(currIndex);
            }
        }
    }
}

void Quadtree::Subdivide(uint32_t nodeIndex)
{
    ZoneScopedN("Quadtree_Subdivide");
    if (nodeIndex >= m_tree.size()) return;
    auto& node = m_tree[nodeIndex];
    if (node.depth >= static_cast<int32_t>(m_maxDepth)) return;
    if (!node.quadrants.empty()) return;

    uint32_t firstChild = GetChildIndex(nodeIndex, Quadrant::PlusXPlusZ);
    if (firstChild + 3 >= m_tree.size()) return;

    const auto& center = node.bound.center;
    const auto& extent = node.bound.extent;
    const glm::vec3 childExtent(extent.x * 0.5f, extent.y, extent.z * 0.5f);
    const std::array<Box, 4> bounds = {
        // PlusXPlusZ
        Box {
            glm::vec3 { center.x + childExtent.x, center.y, center.z + childExtent.z },
            childExtent
        },
        // MinusXPlusZ
        Box {
            glm::vec3 { center.x - childExtent.x, center.y, center.z + childExtent.z },
            childExtent
        },
        // MinusXMinusZ
        Box {
            glm::vec3 { center.x - childExtent.x, center.y, center.z - childExtent.z },
            childExtent
        },
        // PlusXMinusZ
        Box {
            glm::vec3 { center.x + childExtent.x, center.y, center.z - childExtent.z },
            childExtent
        }
    };

    node.quadrants.clear();
    node.quadrants.reserve(4);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t childIndex = firstChild + i;
        auto& child = m_tree[childIndex];
        child.create = true;
        child.depth = node.depth + 1;
        child.quadrant = static_cast<Quadrant>(i);
        child.bound = bounds[i];
        child.nodeList.clear();
        child.nodeList.reserve(m_partitionSize);
        child.quadrants.clear();
        node.quadrants.push_back(&child);
    }

    auto items = std::move(node.nodeList);
    node.nodeList.clear();

    for (const auto& item : items)
    {
        if (auto itemNode = item.node.lock())
        {
            for (uint32_t i = 0; i < 4; ++i)
            {
                uint32_t childIndex = firstChild + i;
                if (Geom::IsIntersect(m_tree[childIndex].bound, item.bound))
                {
                    m_tree[childIndex].nodeList.push_back(item);
                }
            }
        }
    }

    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t childIndex = firstChild + i;
        if (m_tree[childIndex].depth < static_cast<int32_t>(m_maxDepth) &&
            m_tree[childIndex].nodeList.size() > m_partitionSize)
        {
            Subdivide(childIndex);
        }
    }
}

void Quadtree::Subdivide(int32_t depth, Quadrant quadrant)
{
    ZoneScopedN("Quadtree_Subdivide");
    if (depth <= 0 || quadrant == Quadrant::None)
    {
        Subdivide(0);
        return;
    }
    for (size_t i = 0; i < m_tree.size(); ++i)
    {
        if (m_tree[i].create && m_tree[i].depth == depth && m_tree[i].quadrant == quadrant)
        {
            Subdivide(static_cast<uint32_t>(i));
            return;
        }
    }
}

void Quadtree::UpdateNode(Identifier id, const Box& bound)
{
    ZoneScopedN("Quadtree_UpdateNode");
    RemoveNode(id);
    if (auto* sceneNode = SceneNode::FindNode(id))
    {
        AddNode(sceneNode->GetSelf(), bound);
    }
}

void Quadtree::RemoveNode(Identifier id)
{
    ZoneScopedN("Quadtree_RemoveNode");
    for (auto& node : m_tree)
    {
        if (node.create && !node.nodeList.empty())
        {
            std::erase_if(node.nodeList, [id](const LeafNode& node) {
                return node.Id() == id;
            });
        }
    }
}

void Quadtree::RemoveAllNodes()
{
    ZoneScopedN("Quadtree_RemoveAllNodes");
    for (auto& node : m_tree)
    {
        node.create = false;
        node.depth = -1;
        node.quadrant = Quadrant::None;
        node.nodeList.clear();
        node.quadrants.clear();
    }

    if (!m_tree.empty())
    {
        m_tree[0].create = true;
        m_tree[0].depth = 0;
        m_tree[0].quadrant = Quadrant::None;
        m_tree[0].bound = m_bound;
        m_tree[0].nodeList.reserve(m_partitionSize);
    }
}


/**
 * @brief Internal iterative query traversal without deduplication.
 * @tparam T Bound type (Frustum or Box).
 * @param bound Bounding volume to test.
 * @param tree Tree to traverse.
 * @param results Output collection of intersecting scene nodes.
 */
template<typename T>
void Query_Internal(const T& bound, const Array<Quadtree::TreeNode>& tree, HashSet<SceneNode*>& nodes, IScenePartition::QueryInfo* info)
{
    ZoneScopedN("Quadtree_QueryInternal");
    if (tree.empty() || !tree[0].create) return;
    if (!Geom::IsIntersect(tree[0].bound, bound))
    {
        SceneProfiler::RecordPartitionCulled(tree[0]);
        return;
    }

    std::array<uint32_t, 128> stack;
    int top = 0;
    stack[top++] = 0;

    Geom::IntersectResult intersection{};
    const bool profiling = SceneProfiler::IsProfiling();

    while (top > 0)
    {
        uint32_t currIndex = stack[--top];
        const auto& node = tree[currIndex];

        for (const auto& item : node.nodeList)
        {
            ZoneScopedN("QueryIntersectNode");
            // Cull on the bound first; locking the weak_ptr is an atomic op.
            const bool intersect = info ? Geom::IsIntersect(item.bound, bound, &intersection) :
                Geom::IsIntersect(item.bound, bound);
            if (!intersect)
            {
                if (profiling) {
                    if (auto nodePtr = item.node.lock()) SceneProfiler::RecordNodeCulled(*nodePtr);
                }
                continue;
            }
            {
                ZoneScopedN("Populate_ResultList");
                if (auto itemNode = item.node.lock())
                {
                    const bool active = itemNode->IsActive();
                    if (profiling)
                    {
                        if (active) SceneProfiler::RecordNodeReturned(*itemNode);
                        else SceneProfiler::RecordNodeCulled(*itemNode);
                    }
                    // Make sure not to return duplicate results.
                    if (nodes.find(itemNode.get()) == nodes.end() && active)
                    {
                        nodes.emplace(itemNode.get());
                        if (info) {
                            ZoneScopedN("Populate_IntersectionInfo");
                            info->emplace(itemNode->GetId(), intersection);
                        }
                    }
                }
            }
        }

        if (!node.quadrants.empty())
        {
            ZoneScopedN("QueryIntersectQuadrants");
            uint32_t firstChild = 4 * currIndex + 1;
            for (uint32_t q = 0; q < 4; ++q)
            {
                uint32_t childIndex = firstChild + q;
                const auto& item = tree[childIndex];
                if (childIndex < tree.size() && item.create)
                {
                    if (Geom::IsIntersect(item.bound, bound))
                    {
                        stack[top++] = childIndex;
                        continue;
                    }
                    SceneProfiler::RecordPartitionCulled(item);
                }
            }
        }
    }
}

void Quadtree::Query(const Frustum& frustum, HashSet<SceneNode*>& nodes, IScenePartition::QueryInfo* info) const
{
    ZoneScopedN("Quadtree_QueryFrustum");
    Query_Internal(frustum, m_tree, nodes, info);
}

void Quadtree::Query(const Box& bound, HashSet<SceneNode*>& nodes, IScenePartition::QueryInfo* info) const
{
    ZoneScopedN("Quadtree_QueryBox");
    Query_Internal(bound, m_tree, nodes, info);
}

void Quadtree::Query(const Sphere& sphere, HashSet<SceneNode*>& nodes, IScenePartition::QueryInfo* info) const
{
    ZoneScopedN("Quadtree_QuerySphere");
    Query_Internal(sphere, m_tree, nodes, info);
}

void Quadtree::Query(const Ray& ray, HashSet<SceneNode*>& nodes, IScenePartition::QueryInfo* info) const
{
    ZoneScopedN("Quadtree_QueryRay");
    Query_Internal(ray, m_tree, nodes, info);
}

void Quadtree::GetAllSceneNodes(Array<SceneNode*>& results) const
{
    ZoneScopedN("Quadtree_GetAllSceneNodes");
    for (const auto& node : m_tree)
    {
        for (const auto& item : node.nodeList)
        {
            if (auto n = item.node.lock()) {
                results.push_back(n.get());
            }
        }
    }
}

void Quadtree::SetBound(const Box& bound)
{
    ZoneScopedN("Quadtree_SetBound");
    m_bound = bound;
    auto copyTree = m_tree;
    RemoveAllNodes();
    // Rebuild tree from copy
    for (const auto& node : copyTree)
    {
        for (const auto& item : node.nodeList)
        {
            if (auto n = item.node.lock()) {
                AddNode(n, item.bound);
            }
        }
    }
}

void Quadtree::ComputeBound()
{
    ZoneScopedN("Quadtree_ComputeBound");
    for (const auto& node : m_tree)
    {
        for (const auto& item : node.nodeList)
        {
            if (auto n = item.node.lock()) {
                m_bound.Union(item.bound);
            }
        }
    }
}

bool Quadtree::IsOverlap(const Box& bound) const
{
    ZoneScopedN("Quadtree_IsOverlap");
    return Geom::IsIntersect(m_bound, bound);
}
