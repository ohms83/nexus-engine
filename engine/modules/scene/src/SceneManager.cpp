#include "nexus/scene/SceneManager.h"
#include "nexus/scene/renderer/SceneRenderer.h"
#include "nexus/task/TaskScheduler.h"
#include "nexus/task/OneshotTask.h"

#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

DEFINE_LOG(SceneManager);

SceneManager::SceneManager(Ref<TaskScheduler> taskScheduler, Ref<SceneRenderer> renderer)
    : m_taskScheduler(taskScheduler)
    , m_renderer(renderer)
{
}

Ref<Scene> SceneManager::Find(const std::string& name) const
{
    auto itr = std::ranges::find_if(m_sceneList, [name](const Ref<Scene> scene) {
        return scene->GetName() == name;
    });

    if (itr == m_sceneList.end())
    {
        LOG_WARNING(LogSceneManager, std::format("Can't find a scene with name: {}", name));
        return nullptr;
    } 
    return *itr;
}

Ref<Scene> SceneManager::ChangeScene(const std::string& name)
{
    if (auto next = Find(name); next != nullptr)
    {
        return ChangeScene_Internal(next) ? next : nullptr;
    }
    return nullptr;
}

void SceneManager::ChangeSceneDirect(Ref<Scene> scene)
{
    if (std::ranges::find(m_sceneList, scene) == m_sceneList.end()) m_sceneList.push_back(scene);
    ChangeScene_Internal(scene);
}

void SceneManager::PreUpdate()
{
    ZoneScopedN("SceneManager_PreUpdate");
    if (m_current && m_renderer)
    {
        m_renderer->BeginFrame(*m_current);
    }
}

void SceneManager::Update(float dt)
{
    ZoneScopedN("SceneManager_Update");
    if (m_current) m_current->Update(dt);
}

void SceneManager::PostUpdate()
{
    ZoneScopedN("SceneManager_PostUpdate");
}

void SceneManager::Render(RenderSystem &rs)
{
    ZoneScopedN("SceneManager_Render");
    if (m_current && m_renderer)
    {
        m_renderer->Render(rs);
    }
}

void SceneManager::PostRender(RenderSystem &renderSystem)
{
    ZoneScopedN("SceneManager_PostRender");
}

bool SceneManager::ChangeScene_Internal(Ref<Scene> scene)
{    
    if (IsShuttingDown()) return false;

    // Change to the requested scene immdediately if there's no scene running.
    if (!m_current)
    {
        PerformChange(scene);
        return true;
    }

    if (m_next)
    {
        LOG_WARNING(LogSceneManager,
            std::format("There's already scene transitioning in progress. {} => {}",
                m_current->GetName(), m_next->GetName()));
        return false;
    }
    m_next = scene;

    // Schedule the scene transitioning task at the begining of the next frame.
    m_taskScheduler->ScheduleTask(NewRef<OneshotTask>([this]() {
        PerformChange(m_next);
    }), TaskScheduler::UpdatePhase::PreUpdate);

    return true;
}

void SceneManager::PerformChange(Ref<Scene> next)
{
    if (m_current) {
        m_current->OnExit();
        m_current->RemoveAllChildren();
    }
    m_prev = m_current;
    m_current = next;
    m_current->OnEnter();
    m_next.reset();

    sceneChangedCallback(m_prev, m_current);
}