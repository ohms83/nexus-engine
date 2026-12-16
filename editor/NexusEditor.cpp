//
// Created by nutta on 7/18/2025.
//

#include "NexusEditor.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#endif

#include <filesystem>
#include <sstream>

#include "nexus/Engine.h"
#include "nexus/graphics/Model.h"
#include "nexus/graphics/GpuResourceFactory.h"
#include "nexus/editor/widget/PropertyWindow.h"
#include "nexus/editor/EditorEvent.h"
#include "nexus/pattern/MessageBus.h"
#include "nexus/scene/SceneProfiler.h"

#include "utils/CameraUtils.h"

#define LOAD_ASYNC 1

DEFINE_LOG(NexusEditor);

static nxs::Identifier selectedNode{};

#ifdef _WIN32
namespace
{
    DWORD FindProcessIdByName(const wchar_t* processName)
    {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return 0;

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snapshot, &entry))
        {
            do
            {
                if (_wcsicmp(entry.szExeFile, processName) == 0)
                {
                    CloseHandle(snapshot);
                    return entry.th32ProcessID;
                }
            } while (Process32NextW(snapshot, &entry));
        }

        CloseHandle(snapshot);
        return 0;
    }

    void BringProcessWindowToFront(DWORD processId)
    {
        struct WindowSearchContext
        {
            DWORD processId;
            HWND window;
        } context { processId, nullptr };

        EnumWindows(
            [](HWND window, LPARAM data) -> BOOL
            {
                auto& context = *R_CAST<WindowSearchContext*>(data);
                if (!IsWindowVisible(window)) return TRUE;

                DWORD windowProcessId = 0;
                GetWindowThreadProcessId(window, &windowProcessId);
                if (windowProcessId != context.processId) return TRUE;

                if (GetWindow(window, GW_OWNER) == nullptr)
                {
                    context.window = window;
                    return FALSE;
                }
                return TRUE;
            },
            R_CAST<LPARAM>(&context));

        if (context.window)
        {
            if (IsIconic(context.window))
            {
                ShowWindow(context.window, SW_RESTORE);
            }
            SetForegroundWindow(context.window);
        }
    }
}
#endif

static void InitLight(nxs::Scene& scene)
{
    scene.Ambient() = {0.05, 0.05, 0.05};

    {
        auto light = scene.EmplaceChild<nxs::DirectionalLight>("Direct Light 1");
        light->Properties().color =  {4, 4, 4};
        light->Direction() = {10, -10, 0};
    }
    {
        auto light = scene.EmplaceChild<nxs::PointLight>("Red Light");
        light->SetPosition({-50, 50, 0});

        auto& pointLight = light->PointLightProperties();
        pointLight.constant = 0.01f;
        pointLight.linear = 0.0005f;
        pointLight.quadratic = 0.00001f;

        auto& properties = light->Properties();
        properties.color = {0.5f, 0, 0};
        properties.cutoffRange = 500.f;
    }
    {
        auto light = scene.EmplaceChild<nxs::PointLight>("Green Light");
        light->SetPosition({-800, 50, 0});

        auto& pointLight = light->PointLightProperties();
        pointLight.constant = 0.01f;
        pointLight.linear = 0.0005f;
        pointLight.quadratic = 0.00001f;

        auto& properties = light->Properties();
        properties.color = {0, 0.5f, 0};
        properties.cutoffRange = 500.f;
    }
}

int main()
{
    const std::filesystem::path configFile = std::filesystem::path(NXS_ASSETS_DIR) / "config/editorConfig.ini";

    nxs::ApplicationConfig config;
    config.LoadConfig(configFile.string());
    return nxs::RunApplication<NexusEditor>(config);
}

NexusEditor::~NexusEditor()
{
    m_nodeSelectEvent.disconnect();
}

void NexusEditor::InitModel()
{
    const auto engine = nxs::Engine::Instance();
    const auto taskScheduler = engine.GetTaskScheduler();
    const auto resourceManager = engine.GetResourceManager();
    const auto assetPath = GetAssetPath("meshes/sponza-new/sponza.obj");
#if LOAD_ASYNC
    auto loadResult = resourceManager->GetResourceAsync(typeid(nxs::Model), assetPath, *taskScheduler);
    auto waitingTask = std::make_shared<nxs::RepeatTask>(-1, [this, loadResult]() {
        const auto status = loadResult->status.load();
        if (status == nxs::IResourceLoader::LoadResult::Status::Ready)
        {
            LOG_INFO(LogTemp, std::format("Finished loading model {}", loadResult->path));

            auto scene = nxs::Engine::Instance().GetSceneManager()->GetCurrentScene();
            auto model = PTR_CAST<nxs::Model>(loadResult->resource);
            if (!model)
            {
                LOG_ERROR(LogTemp, std::format("Error loading model {}", loadResult->path));
                return false;
            }

            auto filename = std::filesystem::path(model->GetPath()).filename();
            auto modelNode = scene->EmplaceChild<nxs::ModelNode>(filename.string());
            NXS_ASSERT(PTR_CAST<nxs::SceneNode>(modelNode));
            modelNode->SetModel(model);
            scene->RefreshPartition();
            return false;
        }
        else if (status == nxs::IResourceLoader::LoadResult::Status::Failed)
        {
            LOG_INFO(LogTemp, std::format("Error loading model {}!!", loadResult->path));
            return false;
        }
        return true;
    });
    taskScheduler->ScheduleTask(
        waitingTask,
        nxs::TaskScheduler::UpdatePhase::PreUpdate, 
        nxs::TaskScheduler::TaskQueue::MainThread);
#else
    auto scene = nxs::Engine::Instance().GetSceneManager()->GetCurrentScene();
    auto model = resourceManager->Get<nxs::Model>(assetPath);
    auto filename = std::filesystem::path(model->GetPath()).filename();
    auto modelNode = scene->EmplaceChild<nxs::ModelNode>(filename.string());
    NXS_ASSERT(PTR_CAST<nxs::SceneNode>(modelNode));
    modelNode->SetModel(model);
    scene->RefreshPartition();
#endif
}

bool NexusEditor::Init_Internal()
{
    Base::Init_Internal();

    auto& engine = nxs::Engine::Instance();

    auto& renderSystem = GetRenderSystem();
    renderSystem.GetRenderInterface()->SetClearColor(0x303030ff);

    auto sceneManager = engine.GetSceneManager();
    auto scene = sceneManager->EmplaceAndChange<nxs::Scene>("Editor Scene");
    scene->SetPartition(nxs::NewRef<nxs::Quadtree>(
        10, 50,
        nxs::Box {
            glm::vec3(0), glm::vec3(2000.f)
        }
    ));

    InitModel();
    InitLight(*scene);

    m_camera = nxs::editor::CameraUtils::InitCamera(*scene);

    m_sceneGraphWidget = std::make_shared<nxs::SceneGraphWidget>(*sceneManager);
    m_propertyWindow = std::make_shared<nxs::PropertyWindow>(*sceneManager);

    const auto windowMenuName = "Window";
    auto& menu = m_editor->GetMenu();

    menu.AddMenuItem(windowMenuName,
        std::make_shared<nxs::WidgetMenuItem> (
            0,
            "Scene Graph",
            "",
            "",
            m_sceneGraphWidget,
            CAST<nxs::IWidgetOwner&>(*m_editor.get())
        )
    );
    menu.AddMenuItem(windowMenuName,
        std::make_shared<nxs::WidgetMenuItem> (
            0,
            "Property Window",
            "",
            "",
            m_propertyWindow,
            CAST<nxs::IWidgetOwner&>(*m_editor.get())
        )
    );

    const std::string toolsMenuName = "Tools";
    menu.AddMenuItem(toolsMenuName,
        nxs::NewRef<nxs::TriggerMenuItem> (
            1,
            "Tracy Profiler",
            "Open Tracy profiler tool to capture the profile data.",
            "",
            []() {
                const std::filesystem::path profilerPath(NXS_TRACY_PROFILER);
                if (!std::filesystem::exists(profilerPath))
                {
                    LOG_ERROR(LogNexusEditor, std::format(
                        "Tracy Profiler executable not found: {}",
                        profilerPath.string()));
                    return;
                }
#ifdef _WIN32
                if (const DWORD processId = FindProcessIdByName(L"tracy-profiler.exe"))
                {
                    BringProcessWindowToFront(processId);
                    return;
                }

                const HINSTANCE result = ShellExecuteW(
                    nullptr,
                    L"open",
                    profilerPath.c_str(),
                    nullptr,
                    profilerPath.parent_path().c_str(),
                    SW_SHOWNORMAL);
                if (R_CAST<intptr_t>(result) <= 32)
                {
                    LOG_ERROR(LogNexusEditor, std::format(
                        "Failed to open Tracy Profiler: {}",
                        profilerPath.string()));
                }
#else
                LOG_WARNING(LogNexusEditor, "Opening the Tracy Profiler is currently supported only on Windows.");
#endif
            }
        )
    );

    // Attach event hook
    auto newSceneMenu = menu.GetMenuItem("File", "New Scene");
    if (!newSceneMenu) return false;

    newSceneMenu->onSelectedEvent.connect([this](bool selected, const std::string_view name) {
        // Re-init camera
        auto sceneManager = nxs::Engine::Instance().GetSceneManager();
        auto scene = sceneManager->GetNextScene();
        if (!scene) return;

        m_camera = nxs::editor::CameraUtils::InitCamera(*scene);
    });

    auto& msgBus = nxs::MessageBus<std::string_view, nxs::Identifier>::Instance();
    m_nodeSelectEvent = msgBus.Register(nxs::editor::PickNodeEvent, [&](nxs::Identifier id) {
        if (id != m_selectedNode) {
            ReleaseSelectedNode();
        }
        HighlightSelectedNode(id);
    });

    // TODO: Trigger it from a console command and editor menu.
    nxs::Engine::Instance().GetInputManager()->keyDownEventCallback.connect([](const SDL_Keycode key) {
        if (key == SDLK_BACKSLASH) {
            const auto scene = nxs::Engine::Instance().GetSceneManager()->GetCurrentScene();
            NXS_ASSERT(scene);

            auto beginProfile = nxs::NewRef<nxs::OneshotTask>([scene]() {
                nxs::SceneProfiler::Begin(*scene);
            });
            auto endProfile = nxs::NewRef<nxs::OneshotTask>([]() {
                nxs::SceneProfiler::EndAndReport();
            });
            // Start profiling next frame.
            nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                beginProfile,
                nxs::TaskScheduler::UpdatePhase::PreUpdate);
            nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                endProfile,
                nxs::TaskScheduler::UpdatePhase::PostRender);
        }
    });

    return true;
}

void NexusEditor::OnEvent(const SDL_Event& e)
{
    Application::OnEvent(e);
}

void NexusEditor::Render(nxs::RenderSystem& renderSystem)
{
    Application::Render(renderSystem);
}

void NexusEditor::OnKeyDown(const SDL_Keycode key)
{
    Application::OnKeyDown(key);
}

void NexusEditor::OnKeyUp(const SDL_Keycode key)
{
    Application::OnKeyUp(key);
}

void NexusEditor::OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize)
{
    Application::OnResize(screenSize, actualSize);
    auto& properties = m_camera->Properties();
    m_camera->SetProjection(
        45.f,
        CAST<float>(actualSize.x),
        CAST<float>(actualSize.y),
        properties.nearZ,
        properties.farZ);
}

void NexusEditor::Update()
{
    Application::Update();

    const auto selectedNode = m_sceneGraphWidget->GetSelectedNode();
    m_propertyWindow->SetSceneNode(selectedNode);
}

void NexusEditor::ReleaseSelectedNode()
{
    if (!m_selectedNode.IsValid()) return;

    auto node = nxs::SceneNode::FindNode(m_selectedNode);
    if (node)
    {
        auto meshComp = node->GetComponent<nxs::MeshComponent>();
        if (meshComp)
        {
            meshComp->showBoundingSphere = false;
            meshComp->showBoundingBox = false;
        }
    }

    m_selectedNode.Invalidate();
}

void NexusEditor::HighlightSelectedNode(nxs::Identifier id)
{
    if (!id.IsValid()) return;

    auto node = nxs::SceneNode::FindNode(id);
    if (!node) return;

    auto meshComp = node->GetComponent<nxs::MeshComponent>();
    if (!meshComp) return;

    meshComp->showBoundingSphere = true;
    meshComp->showBoundingBox = true;

    m_selectedNode = id;
    LOG_DEBUG(LogNexusEditor, std::format("Picking {}", node->GetName()));
}
