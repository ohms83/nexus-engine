#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/core/Identifier.h"
#include "nexus/geom/Box.h"
#include "nexus/geom/Frustum.h"
#include "nexus/geom/Sphere.h"
#include "nexus/geom/Ray.h"
#include "nexus/geom/Intersect.h"

#include "nexus/container/Array.h"
#include "nexus/container/HashSet.h"
#include "nexus/container/Set.h"
#include "nexus/container/HashMap.h"

#include "SceneNode.h"

NXS_NAMESPACE
{
    class IPartitionArea
    {
    public:
        virtual ~IPartitionArea() = default;

        /**
         * @brief Get all the scene nodes inside this partition (including sub-area).
         * 
         * @return 
         */
        NODISCARD virtual Set<SceneNode*> GetAllNodes() const = 0;
        NODISCARD virtual size_t GetNodeCount() const = 0;
        NODISCARD virtual const Box& GetBoundingBox() const = 0;
        NODISCARD virtual const Array<IPartitionArea*>& GetChildren() const = 0;

        void Traverse(std::function<bool(const IPartitionArea&)> traversal) const
        {
            std::array<const IPartitionArea*, 256> stack;
            size_t top = 0;
            stack[top++] = this;

            while (top > 0)
            {
                const IPartitionArea& part = *stack[--top];
                if (!traversal(part)) continue;

                for (const auto child : part.GetChildren()) {
                    stack[top++] = child;
                }
            }
        }
    };

    struct PartitionEntry : public IPartitionArea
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

        NODISCARD Set<SceneNode*> GetAllNodes() const override;
        NODISCARD size_t GetNodeCount() const override { return node.lock() ? 1 : 0; }
        NODISCARD virtual const Box& GetBoundingBox() const override { return bound; }
        NODISCARD virtual const Array<IPartitionArea*>& GetChildren() const override { static Array<IPartitionArea*> empty; return empty; }
    };

    class IScenePartition
    {
    public:
        virtual ~IScenePartition() = default;

        using QueryInfo = HashMap<Identifier, Geom::IntersectResult>;

        virtual void AddNode(Ref<SceneNode> node, const Box& bound) = 0;
        virtual void UpdateNode(Identifier id, const Box& bound) = 0;
        virtual void RemoveNode(Identifier id) = 0;
        virtual void RemoveAllNodes() = 0;
        virtual void Query(const Frustum& frustum, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const = 0;
        virtual void Query(const Box& bound, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const = 0;
        virtual void Query(const Sphere& sphere, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const = 0;
        virtual void Query(const Ray& ray, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const = 0;
        virtual void GetAllSceneNodes(Array<SceneNode*>& results) const = 0;

        virtual void SetBound(const Box& bound) = 0;
        virtual void ComputeBound() = 0;

        NODISCARD virtual uint32_t GetDepth() const = 0;
        NODISCARD virtual uint32_t GetMaxDepth() const = 0;
        NODISCARD virtual uint32_t GetPartitionSize() const = 0;
        NODISCARD virtual const Box& GetBoundingBox() const = 0;
        NODISCARD virtual size_t GetNodeCount() const = 0;

        NODISCARD virtual const IPartitionArea& GetRootNode() const = 0;
    };

    class DefaultScenePartition : public IScenePartition, public IPartitionArea
    {
    public:
        DefaultScenePartition() = default;
        void AddNode(Ref<SceneNode> node, const Box& bound) override;
        void UpdateNode(Identifier id, const Box& bound) override;
        void RemoveNode(Identifier id) override;
        void RemoveAllNodes() override;
        void Query(const Frustum& frustum, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const override;
        void Query(const Box& bound, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const override;
        void Query(const Sphere& sphere, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const override;
        void Query(const Ray& ray, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const override;
        void GetAllSceneNodes(Array<SceneNode*>& results) const override;

        NODISCARD uint32_t GetDepth() const override { return 1; }
        NODISCARD uint32_t GetMaxDepth() const override { return 1; }
        NODISCARD uint32_t GetPartitionSize() const override { return 1; }
        NODISCARD const Box& GetBoundingBox() const override { return m_bound; }
        NODISCARD size_t GetNodeCount() const override { return m_nodes.size(); }
        NODISCARD const IPartitionArea& GetRootNode() const override { return *this; }
        NODISCARD Set<SceneNode*> GetAllNodes() const override;
        NODISCARD const Array<IPartitionArea*>& GetChildren() const override
        {
            static const Array<IPartitionArea*> empty;
            return empty;
        }

        void SetBound(const Box& bound) override { m_bound = bound; }
        void ComputeBound() override;

    private:
        void UpdateBound(Ref<SceneNode> node);
        Box m_bound;
        Array<PartitionEntry> m_nodes;
    };
}