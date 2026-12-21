#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/core/Identifier.h"
#include "nexus/container/Container.h"
#include "nexus/serialize/Serializeable.h"
#include "nexus/resource/ResourceManager.h"
#include "nexus/reflection/Reflection.h"
#include "nexus/ecs/Ecs.h"
#include "nexus/ecs/Entity.h"
#include "nexus/graphics/RenderingInterface.h"
#include "nexus/geom/Box.h"
#include "nexus/geom/Sphere.h"

#include "Script.h"
#include "component/SceneNodeComponent.h"

#include <string>
#include <memory>
#include <unordered_map>

#include "tracy/Tracy.hpp"

#define IMPLEMENT_NODE(Type, BaseType) \
    IMPLEMENT_REFLECTION(Type, BaseType); \
    static void Register() { \
        SceneNode::s_factoryFunctions[#Type] = [](Ref<entt::registry> registry) { \
            return NewRef<Type>(registry, "New " #Type); \
        }; \
    }

NXS_NAMESPACE
{
    class TaskScheduler;

    /**
     * @brief Hierarchical scene object that owns an ECS entity and manages its transform,
     * child nodes, scripts, and simulation systems.
     *
     * SceneNode instances form a scene graph. A node inherits its active state and
     * world transform from its ancestors, and can create, attach, detach, or remove
     * child nodes.
     */
    class SceneNode : public Entity, public IReflectable
    , public std::enable_shared_from_this<SceneNode>
    {
    public:
        using ChildList = Array<Ref<SceneNode>>;
        using Creator = std::function<Ref<SceneNode>(Ref<entt::registry>)>;

        IMPLEMENT_NODE(SceneNode, IReflectable);

        SceneNode() = delete;
        explicit SceneNode(Ref<entt::registry> registry, std::string  name = "");
        virtual ~SceneNode();

        static Ref<SceneNode> Create(Ref<entt::registry> registry, std::string className);
        static Ref<SceneNode> CreateChild(Ref<SceneNode> parent, std::string className);
        static void GetRegisteredNodeTypes(Array<std::string>& outTypes);

        void AcceptReflector(IReflector& reflector) override;

        VariantData Serialize() const override;
        MAYBE_UNUSED bool Deserialize(const VariantData& data) override;

        /**
         * @brief Resolve object's dependencies. This must be called after `Deserialization`.
         * 
         * @param resourceManager The resource manager used to resolve resources.
         * @param renderingInterface The rendering interface used to resolve graphical elements
         */
        virtual void Resolve(ResourceManager& resourceManager, const RenderingInterface& renderingInterface);
        /**
         * @brief Validate and clamp component properties. This should be performed
         * after deserialization to ensure data integrity (eg. divide by zero prevention).
         * @note This function is optional to implement in derived classes.
         */
        virtual void Validate();

        Ref<SceneNode> GetSelf() { return PTR_CAST<SceneNode>(shared_from_this()); }

        void Destroy();

        NODISCARD Identifier GetId() const { return GetComponent<SceneNodeComponent>()->id; }

        NODISCARD const std::string& GetName() const
        {
            return GetComponent<SceneNodeComponent>()->name;
        }

        void SetName(const std::string& name)
        {
            GetComponent<SceneNodeComponent>()->name = name;
        }

        //! Sets this node's local active state, independently of its ancestors.
        void Activate(bool activate);
        //! Returns true only if this node and all its ancestors are locally active.
        NODISCARD bool IsActive() const;

        template<typename T, typename... Args>
        requires std::derived_from<T, SceneNode>
        MAYBE_UNUSED Ref<T> EmplaceChild(Args&&... args)
        {
            auto node = NewRef<T>(GetRegistry(), std::forward<Args>(args)...);
            AddChild(node);
            return PTR_CAST<T>(node);
        }

        virtual void AddChild(Ref<SceneNode> child);
        void AddChildren(const ChildList& children);
        /**
         * @brief Remove a child node from this node.
         * If @c reparentDescendants is true, the children of the removed node will be reparented to this node.
         * 
         * @param child A reference to the child node to be removed.
         * @param reparentDescendants Whether to reparent the descendants of the removed child to this node. Default is true.
         */
        virtual void RemoveChild(Ref<SceneNode> child, bool reparentDescendants = true);
        void RemoveAllChildren(bool reparentDescendants = true);
        /**
         * @brief Get all direct child nodes.
         * 
         * @param childrenList 
         */
        void GetAllChildren(ChildList& childrenList) const;
        /**
         * @brief Get all descendant nodes; including children of children.
         * 
         * @param childrenList 
         */
        void GetAllDescendants(ChildList& childrenList, bool parentFirst) const;

        template<typename T>
        NODISCARD Array<T*> GetAllDescendantsOfType(bool parentFirst) const
        {
            ZoneScopedN("SceneNode_GetAllDescendantsOfType");
            Array<T*> children;
            AppendAllDescendantsOfType<T>(children, parentFirst);
            return children;
        }

        template<typename TVisitor>
        void VisitDescendants(TVisitor&& visitor) const
        {
            ZoneScopedN("SceneNode_VisitDescendants");
            for (const auto& child : m_children)
            {
                visitor(*child);
                child->VisitDescendants(visitor);
            }
        }

        NODISCARD Ref<SceneNode> FindChild(Identifier id, bool recursive = false);

        /**
         * Find a node with the specified @c name.
         * @param name Node name
         * @return A scene node with specified name or a nullptr, if not found
         */
        NODISCARD Ref<SceneNode> FindNodeWithName(const std::string& name);

        NODISCARD bool HasChild() const { return m_children.size() > 0; }
        NODISCARD size_t GetNumChildren() const { return m_children.size(); }

        NODISCARD Ref<SceneNode> GetParent() const { return m_parent.lock(); }
        MAYBE_UNUSED size_t GetAllAncestors(Array<Ref<SceneNode>>& outAncestors) const;
        void RemoveFromParent(bool reparentDescendants = true);

        template<typename TVisitor>
        void VisitAncestors(TVisitor&& visitor) const
        {
            ZoneScopedN("SceneNode_VisitAncestors");
            auto ancestor = GetParent();
            while (ancestor)
            {
                visitor(*ancestor);
                ancestor = ancestor->GetParent();
            }
        }

        void SetPosition(const glm::vec3& position);
        void SetOrientation(const glm::quat& orientation);
        void SetScale(const glm::vec3& scale);
        NODISCARD const glm::vec3& GetPosition() const;
        NODISCARD const glm::quat& GetOrientation() const;
        NODISCARD const glm::vec3& GetScale() const;

        //! Sets the affine portion of the transform; any projective terms are discarded.
        //! Shear is preserved until rotation or scale is edited.
        void SetLocalTransform(const glm::mat4& transform);
        void SetLocalAffineTransform(const glm::mat4x3& transform);
        //! Returns this node's transform relative to its parent.
        NODISCARD glm::mat4 GetLocalTransform() const;
        NODISCARD const glm::mat4x3& GetLocalAffineTransform() const;
        void UpdateTransform() const;
        //! Rebuilds local transforms and invalidates world transforms for this subtree.
        void UpdateGlobalTransform();
        //! Returns this node's transform composed with all its ancestors.
        NODISCARD glm::mat4 GetGlobalTransform() const;
        //! Affine (4x3) variant of @c GetGlobalTransform; cheaper when the projective row is not needed.
        NODISCARD const glm::mat4x3& GetGlobalAffineTransform() const;
        NODISCARD glm::vec3 GetGlobalPosition() const;
        NODISCARD glm::quat GetGlobalOrientation() const;
        NODISCARD glm::vec3 GetGlobalScale() const;

        void LookAt(const glm::vec3& center, const glm::vec3& up);

        NODISCARD glm::vec3 Right() const;
        NODISCARD glm::vec3 Up() const;
        NODISCARD glm::vec3 Forward() const;

        NODISCARD virtual Sphere GetBoundingSphere() const;
        NODISCARD virtual Box GetBoundingBox() const;

        /**
         * @brief Attach a script to this node.
         *
         * If the script belongs to another node, it is removed from that node first.
         * Scripts are ordered by descending priority.
         *
         * @param script Script instance to attach.
         */
        void AddScript(Ref<Script> script);
        /**
         * @brief Detach a script from this node.
         * @param script Script instance to detach.
         */
        void RemoveScript(Ref<Script> script);

        /**
         * @brief Get the Scripts object
         * 
         * @return const Array<Ref<Script>>& 
         */
        const Array<Ref<Script>>& GetScripts() const
        {
            return m_scripts;
        }

        /**
         * @brief Find a script by its reflection class name.
         * @param type Reflection class name of the script.
         * @return The first matching script, or nullptr if no match is found.
         */
        Ref<Script> FindScriptOfType(const std::string& type);
        /**
         * @brief Find the first script derived from or matching script type T.
         * @tparam T Script type to match.
         * @return The first matching script, or nullptr if no match is found.
         */
        template<typename T>
        Ref<T> FindScriptOfType()
        {
            for (auto& script : m_scripts)
            {
                if (D_CAST<T*>(script.get())) return PTR_CAST<T>(script);
            }
            return nullptr;
        }

        MAYBE_UNUSED uint32_t AddSimulation(ECS::SimulationSystem system);
        void RemoveSimulation(uint32_t id);

        void Update(float dt);

        virtual void OnActivate() {};
        virtual void OnDeactivate() {};
        virtual void OnDestroy() {};
        virtual void OnUpdate(float dt) {}

        /**
         * Find a node with the specified @c id.
         * @param id Node ID
         * @return A scene node with specified ID or a nullptr, if not found
         */
        NODISCARD static SceneNode* FindNode(Identifier id);

        /**
         * Determine whether the specified node is active.
         * @param id Node ID
         * @return true if the node is found and active; otherwise, false.
         */
        NODISCARD static bool IsNodeActive(Identifier id);

    private:
        void InvalidateGlobalTransform();

        template<typename T>
        void AppendAllDescendantsOfType(Array<T*>& children, bool parentFirst) const
        {
            ZoneScopedN("SceneNode_AppendAllDescendantsOfType");
            for (const auto& child : m_children)
            {
                auto tChild = D_CAST<T*>(child.get());
                if (parentFirst && tChild)
                {
                    children.push_back(tChild);
                }

                child->AppendAllDescendantsOfType<T>(children, parentFirst);

                if (!parentFirst && tChild)
                {
                    children.push_back(tChild);
                }
            }
        }

    protected:
        bool m_active = true;
        WeakRef<SceneNode> m_parent;
        ChildList m_children;
        Array<Ref<Script>> m_scripts;

        sigslot::connection m_transformCallback;

        mutable glm::mat4x3 m_transform { 1.0f };
        mutable glm::mat4x3 m_globalTransform { 1.0f };
        mutable bool m_transformDirty = true;
        mutable bool m_globalTransformDirty = true;

        // --- ECS ---
        struct Simulation
        {
            uint32_t id;
            ECS::SimulationSystem system;
        };
        Array<Simulation> m_simulations;

        Ptr<TaskScheduler> m_taskScheduler;

        static HashMap<std::string, Creator> s_factoryFunctions;
        static HashMap<Identifier, SceneNode*> s_nodeRegistry;
    };
}