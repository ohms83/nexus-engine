//
// Created by nutta on 6/18/2025.
//
#include "Application.h"

// Standard headers
#include <format>
#include <iostream>

#ifdef NXS_BUILD_DEBUG
    #include <mimalloc.h>
#endif

// Nexus headers
#include "Engine.h"
#include "nexus/debug/Logger.h"
#include "nexus/debug/FileLogger.h"
#include "nexus/debug/StdOutLogger.h"
#include "editor/Editor.h"
#include "nexus/graphics/debug/Gizmos.h"
#include "nexus/io/InputManager.h"
#include "nexus/time/TimerManager.h"
#include "nexus/task/IntervalTask.h"
#include "nexus/serialize/IniParser.h"
#include "nexus/graphics/RenderDocCapture.h"

// Third-party headers
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "ImGuizmo.h"
#include "implot.h"
#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

DEFINE_LOG(Application);

sigslot::signal<> Application::applicationCloseEvent;

namespace {
    std::atomic<bool> s_quit = false;
}

bool ApplicationConfig::LoadConfig(const std::string& filePath)
{
    IniParser parser;
    if (!parser.Load(filePath)) return false;

    constexpr auto sectionName = "application";

    if (const auto value = parser.GetValue(sectionName, "title"); value.has_value()) title = *value;
    if (const auto value = parser.GetBoolValue(sectionName, "fullscreen"); value.has_value()) fullscreen = *value;
    if (const auto value = parser.GetBoolValue(sectionName, "resizable"); value.has_value()) resizable = *value;
    if (const auto value = parser.GetBoolValue(sectionName, "editMode"); value.has_value()) editMode = *value;
    if (const auto value = parser.GetBoolValue(sectionName, "maximize"); value.has_value()) maximize = *value;

    graphicsConfig.LoadConfig(filePath);
    return true;
}

Application::Application()
{
#ifdef NXS_BUILD_DEBUG
    // mimalloc integration test
    void* ptr = mi_malloc(64);
    NXS_ASSERT(ptr != nullptr && mi_usable_size(ptr) >= 64);
    mi_free(ptr);
#endif
}

Application::~Application()
{
    auto& logger = LogDispatcher::Instance();
    // Shouldn't send out any callback at this point.
    logger.Info(LogApplication, "Shutting down...");

    if (ImGui::GetCurrentContext())
    {
        DestroyImGui();
    }

    TimerManager::Destroy();

    Gizmos::Destroy();

    m_editor.reset();
    m_renderSystem.reset();
    m_renderInterface.reset();
    m_sceneManager.reset();

    Engine::Destroy();

    //Destroy the window
    SDL_Window* sdlWindow = R_CAST<SDL_Window*>(m_window);
    SDL_DestroyWindow(sdlWindow);
    m_window = nullptr;

    SDL_Quit();

    logger.Info(LogApplication, "Shut down");
}

bool Application::Init(const ApplicationConfig& info)
{
    m_config = info;
    LogDispatcher::Init();
    auto& logger = LogDispatcher::Instance();
    logger.AddLoggers({
        NewRef<FileLogger>("debug.log"),
        NewRef<StdOutLogger>()
    });

    //Initialize SDL
    if( SDL_Init( SDL_INIT_VIDEO ) == false )
    {
        LOG_FATAL(LogApplication, std::format("SDL could not initialize! SDL error: {}\n", SDL_GetError()));
        return false;
    }

    int flags = info.fullscreen ? SDL_WINDOW_FULLSCREEN : 0;
    flags |= info.resizable ? SDL_WINDOW_RESIZABLE : 0;
    flags |= info.maximize ? SDL_WINDOW_MAXIMIZED : 0;

    const auto& graphicsConfig = info.graphicsConfig;
    switch (graphicsConfig.api)
    {
    case GraphicsAPI::OpenGL:
        flags |= SDL_WINDOW_OPENGL;
        if (!SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 1))
        {
            LOG_WARNING(LogApplication, std::format("Failed to request an sRGB-capable framebuffer: {}", SDL_GetError()));
        }
        break;
    case GraphicsAPI::Vulkan:
        flags |= SDL_WINDOW_VULKAN;
        break;
    default:
        break;
    }

    flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS;

    m_screenSize.x = graphicsConfig.screenWidth;
    m_screenSize.y = graphicsConfig.screenHeight;
    m_escapeKey = info.quitKey;
    m_window = SDL_CreateWindow(
        info.title.c_str(), m_screenSize.x, m_screenSize.y, flags);

    if (!m_window) {
        LOG_FATAL(LogApplication, std::format("Window could not be created. SDL_Error: {}\n", SDL_GetError()));
        return false;
    }

    SDL_Window* sdlWindow = R_CAST<SDL_Window*>(m_window);
    SDL_GetWindowSizeInPixels(sdlWindow, &m_actualSize.x, &m_actualSize.y);
    const auto log = std::format("Actual window size width: {} height: {}", m_actualSize.x, m_actualSize.y);
    logger.Info(LogApplication, log);

    const auto& engine = Engine::Initialize(m_window, graphicsConfig);
    m_renderSystem = engine.GetRenderSystem();
    m_renderInterface = engine.GetRenderingInterface();
    m_sceneManager = engine.GetSceneManager();

    if (info.editMode)
    {
        m_editor = std::make_unique<Editor>(*this);
    }

    Gizmos::Init(*m_renderSystem, 3);
    TimerManager::Init();

    InitImGui();
    ScheduleLogFlushTask();

    // Initialize RenderDoc, if available, for graphics debugging and capture.
    RenderDocCapture::Initialize();

    return Init_Internal();
}

int Application::BeginMainLoop()
{
    m_timer = TimerManager::Instance().CreateTimer();

    //The event data
    SDL_Event e;
    SDL_zero(e);

    const auto& engine = Engine::Instance();

    auto inputManager = engine.GetInputManager();
    auto& timerManager = TimerManager::Instance();
    const auto taskScheduler = engine.GetTaskScheduler();

    // Main loop.
    s_quit.store(false);
    while(true)
    {
        ZoneScopedN("MainLoop");
        timerManager.Tick();
        m_deltaTime = m_timer->GetDeltaTime();

        PollEvents(e);

        if (s_quit.load()) break;

        {
            ZoneScopedN("Update");
            PreUpdate();

            // Update input
            inputManager->Update();

            Update();

            if (m_editor) m_editor->Update();
            PostUpdate();
        }

        {
            ZoneScopedN("Render");
            m_renderSystem->BeginDraw();
            Gizmos::Clear();

            // Render the scene
            Render(*m_renderSystem);

            BeginDrawUI();

            // Render UIs
            DrawUI();
            if (m_editor) m_editor->Draw(*m_renderSystem);

            EndDrawUI();
            m_renderSystem->EndDraw();

            PostRender(*m_renderSystem);
            TaskScheduler::TransferPendingTasks();
        }
    }
    return 0;
}

void Application::RequestQuit()
{
    // Check whether the application has already begun to quit.
    if (s_quit.load()) return;

    LOG_INFO(LogApplication, "RequestQuit");
    s_quit.store(true);
    // Raises termination flag
    detail::g_shuttingDown = true;
    // Begin tearing down the engine
    Engine::BeginShutdown();
    // Notifies all listeners
    applicationCloseEvent();
}

WindowContext Application::GetWindowContext() const
{
    return m_window;
}

void Application::PreUpdate()
{
    ZoneScopedN("Application_PreUpdate");
    if (m_sceneManager)
    {
        m_sceneManager->PreUpdate();
    }
    TaskScheduler::PreUpdate();

    OnPreUpdate();
}

void Application::Update()
{
    ZoneScopedN("Application_Update");
    if (m_sceneManager)
    {
        m_sceneManager->Update(GetDeltaTime());
    }
    TaskScheduler::Update();

    OnUpdate();
}

void Application::PostUpdate()
{
    ZoneScopedN("Application_PostUpdate");
    if (m_sceneManager)
    {
        m_sceneManager->PostUpdate();
    }
    TaskScheduler::PostUpdate();

    OnPostUpdate();
}

void Application::Render(RenderSystem& rs)
{
    ZoneScopedN("Application_Render");
    if (m_sceneManager)
    {
        m_sceneManager->Render(rs);
    }
}

void Application::PostRender(RenderSystem& rs)
{
    ZoneScopedN("Application_PostRender");
    if (m_sceneManager)
    {
        m_sceneManager->PostRender(rs);
    }
    TaskScheduler::PostRender();

    OnPostRender(rs);
}

void Application::OnEvent(const SDL_Event& e)
{
    ImGui_ImplSDL3_ProcessEvent(&e);

    switch (e.type)
    {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_KEY_DOWN:
        OnKeyDown(e.key.key);
        break;
    case SDL_EVENT_KEY_UP:
        OnKeyUp(e.key.key);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        OnMouseDown(e.button.button, e.button.x, e.button.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        OnMouseUp(e.button.button, e.button.x, e.button.y);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        // OnMouseMove(e.motion.xrel, e.motion.yrel);
        OnMouseMove(e.motion.x, e.motion.y);
        break;
    case SDL_EVENT_WINDOW_METAL_VIEW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESIZED:
        {
            SDL_Window* sdlWindow = R_CAST<SDL_Window*>(m_window);
            SDL_GetWindowSize(sdlWindow, &m_screenSize.x, &m_screenSize.y);
            SDL_GetWindowSizeInPixels(sdlWindow, &m_actualSize.x, &m_actualSize.y);
            OnResize(m_screenSize, m_actualSize);
        }
        break;
    default:
        break;
    }
}

void Application::OnFocusLost()
{
}

void Application::OnFocusGain()
{
}

void Application::OnKeyDown(const SDL_Keycode key)
{
    if (key == m_escapeKey)
    {
        RequestQuit();
    }

    if (ImGui::GetIO().WantCaptureKeyboard) return;
    Engine::Instance().GetInputManager()->OnKeyDown(key);
}

void Application::OnKeyUp(const SDL_Keycode key)
{
    if (ImGui::GetIO().WantCaptureKeyboard) return;
    Engine::Instance().GetInputManager()->OnKeyUp(key);
}

void Application::OnMouseDown(const int32_t buttonId, const float x, const float y)
{
    if (ImGui::GetIO().WantCaptureMouse) return;
    Engine::Instance().GetInputManager()->OnMouseDown(buttonId, x, y);
}

void Application::OnMouseUp(const int32_t buttonId, const float x, const float y)
{
    if (ImGui::GetIO().WantCaptureMouse) return;
    Engine::Instance().GetInputManager()->OnMouseUp(buttonId, x, y);
}

void Application::OnMouseMove(const float x, const float y)
{
    if (ImGui::GetIO().WantCaptureMouse) return;
    Engine::Instance().GetInputManager()->OnMouseMove(x, y);
}

void Application::OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize)
{
    LOG_INFO(LogApplication, std::format("OnResize screenSize: {}x{} actualSize: {}x{}", screenSize.x, screenSize.y, actualSize.x, actualSize.y));
    m_renderSystem->OnResize(actualSize.x, actualSize.y);
}

void Application::PollEvents(SDL_Event& e)
{
    //Get event data
    while(SDL_PollEvent(&e))
    {
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            RequestQuit();
            break;
        }

        OnEvent(e);
    }
}

void Application::InitImGui() const
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;   // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;    // Enable Gamepad Controls
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;       // Enable Docking
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;     // Enable Multi-Viewport / Platform Windows
    io.FontGlobalScale = 1.75f;
    io.ConfigDpiScaleFonts = true;                          // [Experimental] Automatically overwrite style.FontScaleDpi in Begin() when Monitor DPI changes. This will scale fonts but _NOT_ scale sizes/padding for now.
    io.ConfigDpiScaleViewports = true;                      // [Experimental] Scale Dear ImGui and Platform Windows when Monitor DPI changes.

    // Setup ImGui style
    ImGui::StyleColorsDark();
    // When viewports are enabled, tweak WindowRounding/WindowBg so platform windows can look identical to regular ones.
    ImGuiStyle& style = ImGui::GetStyle();
    // --- Make windows transparent ---
    style.Colors[ImGuiCol_WindowBg].w = 0.5f;

    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
        style.WindowRounding = 0.0f;
        style.Colors[ImGuiCol_WindowBg].w = 0.5f;
    }

    // You might also want to adjust the title bar background if it's too opaque
    style.Colors[ImGuiCol_TitleBg].w = 0.8f;
    style.Colors[ImGuiCol_TitleBgActive].w = 0.85f; // Active title bar
    style.Colors[ImGuiCol_TitleBgCollapsed].w =.7f; // Collapsed title bar

    if (const auto api = m_renderInterface->GetConfig().api; api == GraphicsAPI::OpenGL)
    {
        // Setup Platform/Renderer backends
        SDL_Window* sdlWindow = R_CAST<SDL_Window*>(m_window);
        ImGui_ImplSDL3_InitForOpenGL(sdlWindow, m_renderSystem->GetRenderContext().nativeContext);
        ImGui_ImplOpenGL3_Init(nullptr); // Match your core profile version
    }
    else
    {
        // Not yet implemented
        NXS_ASSERT_MSG(false, std::format("Unimplemented graphics API: {}", GraphicsAPIToString(api)));
    }

    // Initializes ImPlot
    ImPlot::CreateContext();
}

void Application::BeginDrawUI() const
{
    ZoneScopedN("BeginDrawUI");
    m_renderInterface->SetFramebufferSRGB(false);
    if (const auto api = m_renderInterface->GetConfig().api; api == GraphicsAPI::OpenGL)
    {
        ImGui_ImplOpenGL3_NewFrame();
    }
    else
    {
        // Not yet implemented
        NXS_ASSERT_MSG(false, std::format("Unimplemented graphics API: {}", GraphicsAPIToString(api)));
    }
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (m_editor) ImGuizmo::BeginFrame();

    ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
}

void Application::EndDrawUI() const
{
    ZoneScopedN("EndDrawUI");
    ImGui::Render();

    if (const auto api = m_renderInterface->GetConfig().api; api == GraphicsAPI::OpenGL)
    {
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
    else
    {
        // Not yet implemented
        NXS_ASSERT_MSG(false, std::format("Unimplemented graphics API: {}", GraphicsAPIToString(api)));
    }

    if (const ImGuiIO& io = ImGui::GetIO(); io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        SDL_Window* backup_current_window = SDL_GL_GetCurrentWindow();
        SDL_GLContext backup_current_context = SDL_GL_GetCurrentContext();
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
        SDL_GL_MakeCurrent(backup_current_window, backup_current_context);
    }
}

// ReSharper disable once CppMemberFunctionMayBeStatic
void Application::DestroyImGui()
{
    ImPlot::DestroyContext();

    if (const auto api = m_renderInterface->GetConfig().api; api == GraphicsAPI::OpenGL)
    {
        ImGui_ImplOpenGL3_Shutdown();
    }

    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void Application::ScheduleLogFlushTask()
{
    const double intervalSeconds = 1.0; // Flush logs every 1 second
    const auto task = NewRef<IntervalTask>(intervalSeconds, [&] {
        LogDispatcher::Instance().Flush();
        return true;
    });
    auto taskScheduler = Engine::Instance().GetTaskScheduler();
    NXS_ASSERT_MSG(taskScheduler != nullptr, "TaskScheduler is not initialized");
    m_flushTask = taskScheduler->ScheduleTask(task);
}
