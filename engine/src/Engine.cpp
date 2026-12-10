//
// Created by nutta on 8/16/2025.
//
#include "Engine.h"
#include "nexus/graphics/ModelLoader.h"
#include "nexus/graphics/MaterialLoader.h"
#include "nexus/graphics/ShaderLoader.h"
#include "nexus/graphics/TextureLoader.h"

#include "nexus/scene/Camera.h"
#include "nexus/scene/Light.h"
#include "nexus/scene/ModelNode.h"

#include "nexus/scene/component/CameraComponent.h"
#include "nexus/scene/component/LightComponent.h"
#include "nexus/scene/component/ModelComponent.h"
#include "nexus/scene/component/MeshComponent.h"
#include "nexus/scene/component/TransformComponent.h"

#include "nexus/scene/renderer/ForwardSceneRenderer.h"

#include "nexus/time/StandardTimeSource.h"
#include "nexus/io/InputManager.h"

USING_NAMESPACE_NXS;

//! Singleton instance.
static Ptr<Engine> s_engine;
static bool s_shuttingDown = false;

NXS_NAMESPACE
{
    bool IsShuttingDown()
    {
        return s_shuttingDown;
    }
}

Engine& Engine::Initialize(WindowContext window, const GraphicsConfig& graphicsConfig)
{
    s_engine = NewPtr<Engine>();
    s_engine->m_inputManager = NewRef<InputManager>();

    auto rhi = RenderingInterface::Create(window, graphicsConfig);
    auto gpuFactory = GetGpuResourceFactory();
    s_engine->m_renderSystem = NewRef<RenderSystem>(rhi, gpuFactory);
    s_engine->m_taskScheduler = NewRef<TaskScheduler>(NewRef<StandardTimeSource>());

    auto renderer = NewRef<ForwardSceneRenderer>(*s_engine->GetRenderSystem());
    renderer->Init(GetGpuResourceFactory(), *s_engine->GetRenderSystem());

    s_engine->m_sceneManager =  NewRef<SceneManager>(
        s_engine->GetTaskScheduler(),
        renderer
    );

    auto resourceManager = NewRef<ResourceManager>();
    resourceManager->RegisterLoader(typeid(Texture), NewPtr<TextureLoader>());
    resourceManager->RegisterLoader(typeid(Shader), NewPtr<ShaderLoader>());
    resourceManager->RegisterLoader(typeid(Material), NewPtr<MaterialLoader>(s_engine->GetRenderingInterface(), *resourceManager));
    resourceManager->RegisterLoader(typeid(Model), NewPtr<ModelLoader>(resourceManager));
    s_engine->m_resourceManager = resourceManager;

    InitModules();
    return *s_engine;
}

void Engine::Destroy()
{
    ShutdownModules();
    s_engine.reset();
}

void Engine::BeginShutdown()
{
    s_shuttingDown = true;
}

Engine& Engine::Instance()
{
    NXS_ASSERT(s_engine != nullptr);
    return *s_engine;
}

void Engine::InitModules()
{
    // TODO: Create each module as a plugin.
    // Init scene modules
    SceneNodeComponent::Register();
    TransformComponent::Register();
    MoveComponent::Register();
    TurningComponent::Register();
    CameraComponent::Register();

    AmbientLightComponent::Register();
    LightProperties::Register();
    DirectLightComponent::Register();
    PointLightComponent::Register();

    ModelComponent::Register();
    MeshComponent::Register();

    SceneNode::Register();
    Camera::Register();
    DirectionalLight::Register();
    PointLight::Register();
    ModelNode::Register();

    // Init Graphics module
}

void Engine::ShutdownModules()
{
}
