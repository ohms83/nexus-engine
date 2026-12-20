//
// Created by nutta on 6/18/2025.
//

#pragma once

#include "nexus/NxsDefine.h"
#include "ApplicationContext.h"

#include <concepts>
#include <string>
#include <filesystem>

#include <glm/glm.hpp>
#include <sigslot/signal.hpp>

#include "nexus/time/Timer.h"
#include "nexus/graphics/Mesh.h"
#include "nexus/graphics/Texture.h"
#include "nexus/graphics/RenderSystem.h"
#include "nexus/scene/SceneManager.h"

#define PURGE_UNUSED_RESOURCES(Manager) do { \
    LOG_INFO(LogResource, "Purge unused resources. Class="#Manager); \
    Get##Manager().PurgeUnused(); \
} while(0);

DECLARE_LOG_EXTERN(Application);

NXS_NAMESPACE
{
    class Editor;

    struct ApplicationConfig
    {
        std::string title;
        GraphicsConfig graphicsConfig;
        bool fullscreen = false;
        bool resizable = false;
        bool editMode = true;
        bool maximize = true;
        int32_t quitKey = SDLK_ESCAPE;

        bool LoadConfig(const std::string& filePath);
    };

    class Application
    {
    public:
        Application();
        virtual ~Application();

        bool Init(const ApplicationConfig& info);
        int BeginMainLoop();

        static void RequestQuit();

        NODISCARD const ApplicationConfig& GetAppConfig() const { return m_config; }

        NODISCARD WindowContext GetWindowContext() const;

        NODISCARD RenderSystem& GetRenderSystem() const
        {
            NXS_ASSERT(m_renderSystem);
            // ReSharper disable once CppDFANullDereference
            return *m_renderSystem;
        }

        NODISCARD SceneManager& GetSceneManager() const
        {
            NXS_ASSERT(m_sceneManager);
            return *m_sceneManager;
        }

        /**
         * Get the desired screen size. This is the same value requested during application
         * initialization.
         * @return The desired screen size in pixels.
         */
        NODISCARD const glm::ivec2& GetScreenSize() const
        {
            return m_screenSize;
        }

        /**
         * Actual screen size in pixel. The value might be higher than screen size in case of
         * the high dpi display.
         * @return The actual screen size in pixel.
         */
        NODISCARD const glm::ivec2& GetActualSize() const
        {
            return m_actualSize;
        }

        //! Get the time since the begining of the application in seconds
        NODISCARD static float GetTimeSinceStart()
        {
            return FLOAT_CAST(SDL_GetTicks()) / 1000.0f;
        }

        //! Get the duration between this and the previous frame in seconds.
        NODISCARD float GetDeltaTime() const
        {
            return m_deltaTime;
        }

        NODISCARD std::string GetAssetPath(const std::string& path) const
        {
            return (std::filesystem::path(GetBaseAssetPath()) / path).string();
        }

        static sigslot::signal<> applicationCloseEvent;

    protected:
        void PreUpdate();
        void Update();
        void PostUpdate();
        void Render(RenderSystem& renderSystem);
        void PostRender(RenderSystem& renderSystem);

        virtual bool Init_Internal() { return true; }
        virtual void OnPreUpdate() {}
        virtual void OnUpdate() {}
        virtual void OnPostUpdate() {}
        virtual void OnRender(RenderSystem& renderSystem) {}
        virtual void OnPostRender(RenderSystem& renderSystem) {}

        virtual void OnEvent(const SDL_Event& e);
        virtual void OnFocusLost();
        virtual void OnFocusGain();
        virtual void OnKeyDown(SDL_Keycode key);
        virtual void OnKeyUp(SDL_Keycode key);
        virtual void OnMouseDown(int32_t buttonId, float x, float y);
        virtual void OnMouseUp(int32_t buttonId, float x, float y);
        virtual void OnMouseMove(float x, float y);
        virtual void OnResize(const glm::ivec2& screenSize, const glm::ivec2& actualSize);

        virtual void DrawUI() {}

        void PollEvents(SDL_Event& e);

        NODISCARD virtual std::string GetBaseAssetPath() const { return NXS_ASSETS_DIR; }

    private:
        void InitImGui() const;
        void BeginDrawUI() const;
        void EndDrawUI() const;
        void DestroyImGui();
        void ScheduleLogFlushTask();

    protected:
        WindowContext m_window = nullptr;
        glm::ivec2 m_screenSize = glm::ivec2(1280, 960);
        glm::ivec2 m_actualSize = glm::ivec2(1280, 960);
        SDL_Keycode m_escapeKey = SDLK_ESCAPE;
        Ptr<Editor> m_editor;

    private:
        ApplicationConfig m_config {};
        Ref<RenderSystem> m_renderSystem;
        Ref<RenderingInterface> m_renderInterface;

        Ref<Timer> m_timer;
        float m_deltaTime = 0.0f;

        Ref<SceneManager> m_sceneManager;
        /// @brief Task ID for the scheduled task to flush logs automatically. This is used to ensure that logs are flushed at regular intervals during the application's runtime.
        uint64_t m_flushTask{};
    };

    template<typename T>
    requires std::derived_from<T, Application>
    int RunApplication(const ApplicationConfig& initInfo)
    {
        T application = T();
        if (!application.Init(initInfo)) {
            LOG_ERROR(LogApplication, "Failed to initialize application!");
            return -1;
        }
        return application.BeginMainLoop();
    }
}
