#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/core/Identifier.h"
#include "nexus/container/Array.h"
#include "nexus/geom/Box.h"
#include "nexus/geom/Frustum.h"
#include "nexus/geom/Sphere.h"
#include "nexus/geom/Ray.h"
#include "nexus/geom/Intersect.h"

#include "SceneNode.h"

NXS_NAMESPACE
{
    class IPartitionNode
    {
    public:
        virtual ~IPartitionNode() = default;

        NODISCARD virtual size_t GetNodeCount() const = 0;
        NODISCARD virtual const Box& GetBoundingBox() const = 0;
        NODISCARD virtual const Array<IPartitionNode*>& GetChildren() const = 0;
    };

    struct PartitionEntry : public IPartitionNode
    {
        WeakRef<SceneNode> node;
        Box bound;

        PartitionEntry() = default;
        PartitionEntry(const WeakRef<SceneNode>& nodeRef, const Box& bounds)
            : node(nodeRef)
            , bound(bounds)
        {
        }

        Identifier Id() const {
            auto nodeRef = node.lock();
            return nodeRef ? nodeRef->GetId() : Identifier{};
        }

        bool operator == (const PartitionEntry& rhs) const {
            const auto id = Id();
            return id.IsValid() && id == rhs.Id();
        }

        bool operator < (const PartitionEntry& rhs) const {
            const auto id = Id();
            return id.IsValid() && id < rhs.Id();
        }

        NODISCARD size_t GetNodeCount() const override { return node.lock() ? 1 : 0; }
        NODISCARD virtual const Box& GetBoundingBox() const override { return bound; }
        NODISCARD virtual const Array<IPartitionNode*>& GetChildren() const override { static Array<IPartitionNode*> empty; return empty; }
    };

    struct QueryResult
    {
        Ref<SceneNode> node;
        Geom::IntersectResult intersection;

        bool operator == (const QueryResult& rhs) const {
            return node && rhs.node && node->GetId() == rhs.node->GetId();
        }

        bool operator < (const QueryResult& rhs) const {
            if (!node || !rhs.node) return !node && rhs.node;
            return node->GetId() < rhs.node->GetId();
        }
    };

    class IScenePartition
    {
    public:
        virtual ~IScenePartition() = default;

        virtual void AddNode(Ref<SceneNode> node, const Box& bound) = 0;
        virtual void UpdateNode(Identifier id, const Box& bound) = 0;
        virtual void RemoveNode(Identifier id) = 0;
        virtual void RemoveAllNodes() = 0;
        virtual void Query(const Frustum& frustum, Array<QueryResult>& results) const = 0;
        virtual void Query(const Box& bound, Array<QueryResult>& results) const = 0;
        virtual void Query(const Sphere& sphere, Array<QueryResult>& results) const = 0;
        virtual void Query(const Ray& ray, Array<QueryResult>& results) const = 0;
        virtual void GetAllSceneNodes(Array<SceneNode*>& results) const = 0;

        virtual void SetBound(const Box& bound) = 0;
        virtual void ComputeBound() = 0;

        NODISCARD virtual uint32_t GetDepth() const = 0;
        NODISCARD virtual uint32_t GetMaxDepth() const = 0;
        NODISCARD virtual uint32_t GetPartitionSize() const = 0;
        NODISCARD virtual const Box& GetBoundingBox() const = 0;
        NODISCARD virtual size_t GetNodeCount() const = 0;
    };

    class DefaultScenePartition : public IScenePartition
    {
    public:
        DefaultScenePartition() = default;
        void AddNode(Ref<SceneNode> node, const Box& bound) override;
        void UpdateNode(Identifier id, const Box& bound) override;
        void RemoveNode(Identifier id) override;
        void RemoveAllNodes() override;
        void Query(const Frustum& frustum, Array<QueryResult>& results) const override;
        void Query(const Box& bound, Array<QueryResult>& results) const override;
        void Query(const Sphere& sphere, Array<QueryResult>& results) const override;
        void Query(const Ray& ray, Array<QueryResult>& results) const override;
        void GetAllSceneNodes(Array<SceneNode*>& results) const override;
        uint32_t GetDepth() const override { return 1; }
        uint32_t GetMaxDepth() const override { return 1; }
        uint32_t GetPartitionSize() const override { return 1; }
        const Box& GetBoundingBox() const override { return m_bound; }
        size_t GetNodeCount() const override { return m_nodes.size(); }

        void SetBound(const Box& bound) override { m_bound = bound; }
        void ComputeBound() override;

    private:
        void UpdateBound(Ref<SceneNode> node);
        Box m_bound;
        Array<PartitionEntry> m_nodes;
    };
}