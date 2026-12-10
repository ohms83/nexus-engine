#include "nexus/scene/ModelNode.h"
#include "nexus/scene/component/ModelComponent.h"
#include "nexus/scene/component/MeshComponent.h"

#include <format>
#include <filesystem>

USING_NAMESPACE_NXS;

static uint32_t s_numNode = 0;

ModelNode::ModelNode(Ref<entt::registry> registry, std::string name)
    : SceneNode(registry, std::move(name))
{
    AddComponent<ModelComponent>();
}

Box ModelNode::GetBoundingBox() const
{
    return m_model ? m_model->GetBoundingBox() : Box {};
}

void ModelNode::SetModel(Ref<Model> model)
{
    ModelComponent& modelComp = *GetComponent<ModelComponent>();
    modelComp.SetModel(model);
    for (const auto mesh : model->GetMeshes())
    {
        auto child = EmplaceChild<SceneNode>(mesh->GetName());
        child->AddComponent<MeshComponent>()->SetMesh(mesh);
    }
}

void ModelNode::Resolve(ResourceManager& resourceManager, const RenderingInterface& renderingInterface)
{
    Base::Resolve(resourceManager, renderingInterface);

    m_model = resourceManager.Get<Model>(GetComponent<ModelComponent>()->modelPath);
    SetModel(m_model);
}