#include "nexus/scene/SceneNode.h"

#include "nexus/container/Array.h"
#include "nexus/core/Hasher.h"
#include "nexus/debug/LogDispatcher.h"
#include "nexus/ecs/Component.h"
#include "nexus/math/Matrix.h"
#include "nexus/scene/component/TransformComponent.h"
#include "nexus/scene/component/MeshComponent.h"
#include "nexus/task/TaskScheduler.h"

#include <utility>
#include <chrono>

USING_NAMESPACE_NXS;

DEFINE_LOG(SceneNode);

static uint32_t s_runningId = 0;

HashMap<std::string, SceneNode::Creator> SceneNode::s_factoryFunctions;
HashMap<Identifier, SceneNode*> SceneNode::s_nodeRegistry;

SceneNode::SceneNode(Ref<entt::registry> registry, std::string name)
    : Entity(registry)
{
    NXS_ASSERT(s_runningId < NXS_MAX_IDENTIFIER);
    if (name.empty())
    {
        name = std::format("SceneNode_{}", s_runningId);
    }

    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();

    auto [nodeComp, transformComp] = AddComponents<SceneNodeComponent, TransformComponent>();
    nodeComp->id = Hasher().Hash32(std::format("{}_{}_{}", name, milliseconds, s_runningId++));
    nodeComp->name = std::move(name);
    s_nodeRegistry.emplace(nodeComp->id, this);

    m_transformCallback = transformComp->onTransformDirty.connect([this](const TransformComponent&, TransformComponent::ComponentType) {
        m_transformDirty = true;
        InvalidateGlobalTransform();
    });
}

SceneNode::~SceneNode()
{
    m_transformCallback.disconnect();
    OnDestroy();
    for (const auto& child : m_children)
    {
        child->InvalidateGlobalTransform();
    }
    s_nodeRegistry.erase(GetId());
}

void SceneNode::Destroy()
{
    // TODO: With how the scene nodes are passed around as shared pointers, there's no
    // effective way to implement this yet. We need to implement a new memory management first.
    NXS_ASSERT(false);
}

Ref<SceneNode> SceneNode::Create(Ref<entt::registry> registry, std::string className)
{
    if (s_factoryFunctions.find(className) != s_factoryFunctions.end())
    {
        return s_factoryFunctions[className](registry);
    }
    return nullptr;
}

Ref<SceneNode> SceneNode::CreateChild(Ref<SceneNode> parent, std::string className)
{
    if (auto child = Create(parent->GetRegistry(), className); child != nullptr)
    {
        parent->AddChild(child);
        return child;
    }
    return nullptr;
}

void SceneNode::GetRegisteredNodeTypes(Array<std::string>& outTypes)
{
    for (const auto& [key, _] : s_factoryFunctions)
    {
        outTypes.push_back(key);
    }
}

void SceneNode::AcceptReflector(IReflector& reflector)
{
    reflector.SetMarker("Properties");

    // It makes more sense to display the node's ID and name 
    // earlier than anything else.
    auto sceneNodeComp = GetComponent<SceneNodeComponent>();
    {
        const IReflector::ObjectScope scope(reflector, sceneNodeComp);
        sceneNodeComp->AcceptReflector(reflector);
    }

    auto active = m_active;
    if (reflector.VisitBool("Active", active))
    {
        Activate(active);
    }

    const auto registry = GetRegistry();
    for (const auto id : GetRegisteredComponentIDs())
    {
        if (!IComponent::HasRegisteredID(id)) continue;

        const auto storage = registry->storage(id);
        if (storage && storage->contains(m_entity))
        {
            auto componentPtr = R_CAST<IReflectable*>(storage->value(m_entity));
            if (componentPtr->ClassName() == SceneNodeComponent::StaticClassName()) continue;

            const IReflector::ObjectScope scope(reflector, componentPtr);
            componentPtr->AcceptReflector(reflector);
        }
    }

    for (auto script : m_scripts)
    {
        const IReflector::ObjectScope scope(reflector, script.get());
        script->AcceptReflector(reflector);
    }
}

VariantData SceneNode::Serialize() const
{
    auto data = VariantData::Map();
    data["__class__"] = ClassName();
    // Node data
    data["active"] = m_active;
    data["children"] = VariantData::Array();
    for (const auto child : m_children)
    {
        data["children"].PushBack(child->Serialize());
    }

    auto& components = data["components"] = VariantData::Array();

    // Component data
    const auto registry = GetRegistry();
    for (const auto id : GetRegisteredComponentIDs())
    {
        if (!IComponent::HasRegisteredType(id)) continue;

        const auto storage = registry->storage(id);
        if (storage && storage->contains(m_entity))
        {
            auto componentPtr = R_CAST<ISerializeable*>(storage->value(m_entity));
            components.PushBack(componentPtr->Serialize());
        }
    }

    return data;
}

bool SceneNode::Deserialize(const VariantData &data)
{
    if (!data.IsMap())
    {
        LOG_ERROR(LogSerialize, std::format("Invalid data type. Type={}", NxsGetTypeString(data.GetType())));
        return false;
    }
    
    if (data["__class__"] != ClassName()) {
        LOG_ERROR(LogSerialize,
            std::format("Unexpected object class. Expected={}, Actual={}", ClassName(), data["__class__"].GetString()));
        return false;
    }

    if (data.HasKey("active"))
    {
        m_active = data["active"].GetBool();
    }
    else
    {
        for (const auto& component : data["components"].GetArray())
        {
            if (component["__class__"].GetString() == "SceneNodeComponent" && component.HasKey("active"))
            {
                m_active = component["active"].GetBool();
                break;
            }
        }
    }
    for (const auto child : data["children"].GetArray())
    {
        const auto className = child["__class__"].GetString();
        if (auto node = CreateChild(GetSelf(), className); node != nullptr)
        {
            if (!node->Deserialize(child))
            {
                LOG_WARNING(LogSerialize, std::format(
                    "Failed to deserialize child node. Parent={}, ChildClass={}",
                    GetName(), className));
            }
        }
        else
        {
            LOG_WARNING(LogSerialize, std::format(
                "Failed to create child node during deserialization. Parent={}, ChildClass={}",
                GetName(), className));
        }
    }

    for (const auto compData : data["components"].GetArray())
    {
        const auto className = compData["__class__"].GetString();
        auto transform = GetComponent<TransformComponent>();
        if (className == "PositionComponent")
        {
            transform->SetPosition(compData["position"].GetVec3());
            continue;
        }
        if (className == "OrientationComponent")
        {
            transform->SetAngles(compData["orient"].GetVec3());
            continue;
        }
        if (className == "ScaleComponent")
        {
            transform->SetScale(compData["scale"].GetVec3());
            continue;
        }
        if (!IComponent::HasRegisteredClassName(className))
        {
            LOG_WARNING(LogSerialize, std::format(
                "Unknown component class during deserialization. Node={}, ComponentClass={}",
                GetName(), className));
            continue;
        }

        auto componentId = IComponent::GetRegisteredTypeID(className);
        IComponent* component = nullptr;
        if (!HasComponent(componentId))
        {
            component = IComponent::AddComponent(className, *this);
        }
        else
        {
            component = GetComponent(componentId);
        }

        if (!component)
        {
            LOG_WARNING(LogSerialize, std::format(
                "Component not found in the entity during deserialization. Node={}, ComponentClass={}",
                GetName(), className));
            continue;
        }
        if (!component->Deserialize(compData))
        {
            LOG_ERROR(LogSerialize, std::format(
                "Failed to deserialize component. Node={}, ComponentClass={}", GetName(), className));
            return false;
        }
    }

    return true;
}

void SceneNode::Resolve(ResourceManager& resourceManager, const RenderingInterface& renderingInterface)
{
    Array<IComponent*> components;
    GetAllComponents(components);

    for (auto component : components)
    {
        if (!component) continue;
        component->Resolve(resourceManager, renderingInterface);
    }

    for (const auto child : m_children)
    {
        child->Resolve(resourceManager, renderingInterface);
    }

    Validate();

    // Activation callback must be called after all the dependencies are resolved.
    if (IsActive()) OnActivate();
    else OnDeactivate();
}

void SceneNode::Validate()
{
    // Validate all components
    Array<IComponent*> components;
    GetAllComponents(components);

    for (auto component : components)
    {
        if (!component) continue;
        component->Validate();
    }

    // Validate all children
    for (const auto child : m_children)
    {
        child->Validate();
    }
}

void SceneNode::Activate(const bool activate)
{
    if (m_active != activate)
    {
        m_active = activate;
        if (activate) OnActivate();
        else OnDeactivate();
    }
}

bool SceneNode::IsActive() const
{
    if (!m_active) return false;
    for (auto parent = m_parent.lock(); parent != nullptr; parent = parent->m_parent.lock())
    {
        if (!parent->m_active) return false;
    }
    return true;
}

void SceneNode::AddChild(Ref<SceneNode> child)
{
    ZoneScopedN("SceneNode_AddChild");
    if (!child) return;

    const auto self = GetSelf();
    for (auto ancestor = self; ancestor; ancestor = ancestor->m_parent.lock())
    {
        if (ancestor == child)
        {
            LOG_WARNING(LogSceneNode, "Cannot add a scene node as its own ancestor.");
            return;
        }
    }

    const auto previousParent = child->m_parent.lock();
    if (previousParent == self) return;
    if (previousParent)
    {
        std::erase(previousParent->m_children, child);
    }

    child->m_parent = self;
    m_children.push_back(child);
    child->UpdateGlobalTransform();
}

void SceneNode::SetPosition(const glm::vec3& position)
{
    ZoneScopedN("SceneNode_SetPosition");
    auto transform = GetComponent<TransformComponent>();
    if (!transform) return;
    transform->SetPosition(position);
}

void SceneNode::SetOrientation(const glm::quat& orientation)
{
    ZoneScopedN("SceneNode_SetOrientation");
    auto transform = GetComponent<TransformComponent>();
    if (!transform) return;
    transform->SetQuaternion(orientation);
}

void SceneNode::SetScale(const glm::vec3& scale)
{
    ZoneScopedN("SceneNode_SetScale");
    auto transform = GetComponent<TransformComponent>();
    if (!transform) return;
    transform->SetScale(scale);
}

void SceneNode::SetLocalTransform(const glm::mat4& transform)
{
    ZoneScopedN("SceneNode_SetLocalTransform");
    glm::mat4x3 affine(1.0f);
    for (glm::length_t column = 0; column < 4; ++column) affine[column] = glm::vec3(transform[column]);
    SetLocalAffineTransform(affine);
}

void SceneNode::SetLocalAffineTransform(const glm::mat4x3& transform)
{
    GetComponent<TransformComponent>()->SetAffine(transform);
}

const glm::vec3& SceneNode::GetPosition() const
{
    auto transform = GetComponent<TransformComponent>();
    static const glm::vec3 defaultPosition(0.0f);
    return transform ? transform->GetPosition() : defaultPosition;
}

const glm::quat& SceneNode::GetOrientation() const
{
    auto transform = GetComponent<TransformComponent>();
    static const glm::quat defaultOrient(1.0f, 0.0f, 0.0f, 0.0f);
    return transform ? transform->GetQuaternion() : defaultOrient;
}

const glm::vec3& SceneNode::GetScale() const
{
    auto transform = GetComponent<TransformComponent>();
    static const glm::vec3 defaultScale(1.0f);
    return transform ? transform->GetScale() : defaultScale;
}

glm::mat4 SceneNode::GetLocalTransform() const
{
    return Matrix::ExpandAffine(GetLocalAffineTransform());
}

const glm::mat4x3& SceneNode::GetLocalAffineTransform() const
{
    UpdateTransform();
    return m_transform;
}

void SceneNode::UpdateTransform() const
{
    ZoneScopedN("SceneNode_UpdateTransform");
    if (!m_transformDirty) return;

    const auto transform = GetComponent<TransformComponent>();
    if (transform)
    {
        m_transform = transform->GetAffine();
    }

    m_transformDirty = false;
}

void SceneNode::UpdateGlobalTransform()
{
    ZoneScopedN("SceneNode_UpdateGlobalTransform");
    m_transformDirty = true;
    UpdateTransform();
    m_globalTransformDirty = true;
    for (const auto& child : m_children)
    {
        child->UpdateGlobalTransform();
    }
}

void SceneNode::InvalidateGlobalTransform()
{
    if (m_globalTransformDirty) return;
    m_globalTransformDirty = true;
    for (const auto& child : m_children)
    {
        child->InvalidateGlobalTransform();
    }
}

const glm::mat4x3& SceneNode::GetGlobalAffineTransform() const
{
    ZoneScopedN("SceneNode_GetGlobalAffineTransform");
    if (m_globalTransformDirty)
    {
        UpdateTransform();
        auto parent = m_parent.lock();
        m_globalTransform = parent
            ? Matrix::ComposeAffine(parent->GetGlobalAffineTransform(), m_transform)
            : m_transform;
        m_globalTransformDirty = false;
    }
    return m_globalTransform;
}

glm::mat4 SceneNode::GetGlobalTransform() const
{
    return Matrix::ExpandAffine(GetGlobalAffineTransform());
}

glm::vec3 SceneNode::GetGlobalPosition() const
{
    ZoneScopedN("SceneNode_GetGlobalPosition");
    return GetGlobalAffineTransform()[3];
}

glm::quat SceneNode::GetGlobalOrientation() const
{
    ZoneScopedN("SceneNode_GetGlobalOrientation");
    const auto localOrientation = GetOrientation();
    const auto parent = m_parent.lock();
    return parent ? parent->GetGlobalOrientation() * localOrientation : localOrientation;
}

glm::vec3 SceneNode::GetGlobalScale() const
{
    ZoneScopedN("SceneNode_GetGlobalScale");
    const auto& globalTransform = GetGlobalAffineTransform();
    return {
        glm::length(globalTransform[0]),
        glm::length(globalTransform[1]),
        glm::length(globalTransform[2])
    };
}

void SceneNode::LookAt(const glm::vec3& center, const glm::vec3& up)
{
    if (auto transform = GetComponent<TransformComponent>())
    {
        transform->LookAt(GetPosition(), center, up);
    }
}

glm::vec3 SceneNode::Right() const
{
    static const glm::vec3 right = {1, 0, 0};
    return GetOrientation() * right;
}

glm::vec3 SceneNode::Up() const
{
    static const glm::vec3 up = {0, 1, 0};
    return GetOrientation() * up;
}

glm::vec3 SceneNode::Forward() const
{
    static const glm::vec3 forward = {0, 0, -1};
    return GetOrientation() * forward;
}

Sphere SceneNode::GetBoundingSphere() const
{
    // TODO: Use another component for querying the bounding sphere
    // instead of MeshComponent
    static const Sphere tmpBound {};
    auto meshComp = GetComponent<MeshComponent>();
    if (!meshComp) {
        return tmpBound;
    }

    auto mesh = meshComp->GetMesh();
    if (!mesh) {
        return tmpBound;
    }

    const auto& sphere = mesh->GetSphere();
    const auto modelMtx = GetGlobalAffineTransform();
    const float maxScale = glm::compMax(GetGlobalScale());
    return Sphere(
        glm::vec3(modelMtx * glm::vec4(sphere.center, 1.0f)),
        maxScale * sphere.radius
    );
}

Box SceneNode::GetBoundingBox() const
{
    // TODO: Use another component for querying the bounding box
    // instead of MeshComponent
    static const Box tmpBound {};
    auto meshComp = GetComponent<MeshComponent>();
    if (!meshComp) {
        return tmpBound;
    }

    auto mesh = meshComp->GetMesh();
    if (!mesh) {
        return tmpBound;
    }

    const auto& box = mesh->GetBox();
    const auto modelMtx = GetGlobalAffineTransform();
    return Box {
        glm::vec3(modelMtx * glm::vec4(box.center, 1.0f)),
        GetGlobalScale() * box.extent
    };
}

void SceneNode::AddChildren(const ChildList& children)
{
    std::ranges::for_each(children, [&](Ref<SceneNode> child) {
        AddChild(child);
    });
}

void SceneNode::RemoveChild(Ref<SceneNode> node, bool reparentDescendants)
{
    ZoneScopedN("SceneNode_RemoveChild");
    if (IsShuttingDown() || !node) return;

    const size_t numRemoved = std::erase_if(m_children, [&](const Ref<SceneNode>& child) {
        return child == node;
    });

    if (numRemoved == 0)
    {
        LOG_WARNING(LogSceneNode, std::format("Failed to remove node '{}' from its parent '{}'.", node->GetName(), GetName()));
        return;
    }

    SceneNode::ChildList children;
    node->m_parent.reset();
    node->UpdateGlobalTransform();

    if (reparentDescendants)
    {
        node->GetAllChildren(children);
        AddChildren(children);
    }
}

void SceneNode::RemoveAllChildren(bool removeDescendant)
{
    if (IsShuttingDown()) return;

    const auto parent = m_parent.lock();
    auto children = std::move(m_children);
    m_children.clear();
    if (!removeDescendant && parent)
    {
        parent->AddChildren(children);
    }
    else
    {
        for (const auto& child : children)
        {
            child->m_parent.reset();
            child->UpdateGlobalTransform();
        }
    }
}

void SceneNode::GetAllChildren(ChildList& childrenList) const
{
    ZoneScopedN("SceneNode_GetAllChildren");
    for (auto child : m_children) childrenList.push_back(child);
}

void SceneNode::GetAllDescendants(ChildList& childrenList, bool parentFirst) const
{
    ZoneScopedN("SceneNode_GetAllDescendants");
    for (auto child : m_children)
    {
        if (parentFirst) childrenList.push_back(child);
        child->GetAllDescendants(childrenList, parentFirst);
        if (!parentFirst) childrenList.push_back(child);
    }
}

Ref<SceneNode> SceneNode::FindChild(const Identifier id, bool recursive)
{
    ZoneScopedN("SceneNode_FindChild");
    if (IsShuttingDown()) return nullptr;

    if (GetId() == id) return GetSelf();

    for (const auto child : m_children)
    {
        if (child->GetId() == id) return child;
        if (recursive)
        {
            if (auto node = child->FindChild(id, true); node != nullptr) return node;
        }
    }

    return nullptr;
}

Ref<SceneNode> SceneNode::FindNodeWithName(const std::string& name)
{
    ZoneScopedN("SceneNode_FindNodeWithName");
    if (IsShuttingDown()) return nullptr;

    for (const auto child : m_children)
    {
        if (child->GetName() == name) return child;
        if (auto node = child->FindNodeWithName(name); node != nullptr) return node;
    }

    return nullptr;
}

size_t SceneNode::GetAllAncestors(Array<Ref<SceneNode>>& outAncestors) const
{
    outAncestors.clear();
    VisitAncestors([&outAncestors, this](SceneNode& node) {
        outAncestors.push_back(node.GetSelf());
    });
    return outAncestors.size();
}

void SceneNode::RemoveFromParent(bool reparentDescendants)
{
    if (const auto parent = m_parent.lock())
    {
        parent->RemoveChild(GetSelf(), reparentDescendants);
    }
}

void SceneNode::AddScript(Ref<Script> script)
{
    if (auto owner = script->GetOwner(); owner != nullptr) owner->RemoveScript(script);

    script->SetOwner(GetSelf());
    m_scripts.push_back(script);

    std::ranges::sort(m_scripts, std::ranges::greater{}, &Script::GetPriority);
}

void SceneNode::RemoveScript(Ref<Script> script)
{
    if (!script || !script->GetOwner()) return;

    std::erase(m_scripts, script);
}

Ref<Script> SceneNode::FindScriptOfType(const std::string& type)
{
    for (auto& script : m_scripts)
    {
        if (script->ClassName() == type) return script;
    }
    return nullptr;
}

void SceneNode::Update(float dt)
{
    ZoneScopedN("SceneNode_Update");
    std::ranges::for_each(m_scripts, [dt](Ref<Script> script) {
        script->Update(dt);
    });

    auto& registry = *GetRegistry();
    std::ranges::for_each(m_simulations, [dt, &registry](Simulation& sim) {
        sim.system(registry, dt);
    });

    std::ranges::for_each(m_children, [dt](Ref<SceneNode> node) {
        node->Update(dt);
    });

    OnUpdate(dt);
}

uint32_t SceneNode::AddSimulation(ECS::SimulationSystem system)
{
    static uint32_t runningNumber = 0;
    m_simulations.push_back({ runningNumber, system });
    return runningNumber++;
}

void SceneNode::RemoveSimulation(uint32_t id)
{
    if (auto itr = std::ranges::find(m_simulations, id, &Simulation::id); itr != m_simulations.end()) {
        m_simulations.erase(itr);
    }
}

SceneNode* SceneNode::FindNode(Identifier id)
{
    ZoneScopedN("SceneNode_FindNode");
    auto it = s_nodeRegistry.find(id);
    return (it != s_nodeRegistry.end()) ? it->second : nullptr;
}

bool SceneNode::IsNodeActive(Identifier id)
{
    if (auto node = FindNode(id); node != nullptr) {
        return node->IsActive();
    }
    return false;
}
