#include "nexus/Nexus.h"
#include "nexus/console/ConsoleCommand.h"
#include "nexus/scene/SceneProfiler.h"
#include "nexus/graphics/GraphicsProfiler.h"
#include "nexus/graphics/RenderDocCapture.h"

namespace nxs
{
    void RegisterDefaultConsoleCommands()
    {
        static ConsoleCommand s_profileSceneCommand(
            "profilescene", [](const Array<std::string>&) {
                auto scene = Engine::Instance().GetSceneManager()->GetCurrentScene();
                if (!scene) return Console::Error::InvalidParam;

                // Start profiling next frame.
                nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                    NewRef<OneshotTask>([scene]() {
                        nxs::SceneProfiler::Begin(*scene);
                    }),
                    nxs::TaskScheduler::UpdatePhase::PreUpdate
                );
                nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                    NewRef<OneshotTask>([]() {
                        nxs::SceneProfiler::EndAndReport();
                    }),
                    nxs::TaskScheduler::UpdatePhase::PostRender
                );
                return Console::Error::None;
            }, "Start capturing scene's statistic using Scene Profiler on the next frame."
        );
        
        static ConsoleCommand s_profileGPUCommand(
            "profilegpu", [](const Array<std::string>&) {
                // Start profiling next frame.
                nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                    NewRef<OneshotTask>([]() {
                        GraphicsProfiler::Enable(true);
                    }),
                    nxs::TaskScheduler::UpdatePhase::PreUpdate
                );
                nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                    nxs::NewRef<nxs::OneshotTask>([]() {
                        GraphicsProfiler::EndFrameAndReport();
                        GraphicsProfiler::Enable(false);
                    }),
                    nxs::TaskScheduler::UpdatePhase::PostRender
                );
                return Console::Error::None;
            }, "Capture the next frame for GPU profiling."
        );
        
        static ConsoleCommand s_renderdocCapture(
            "framecapture", [](const Array<std::string>&) {
                RenderDocCapture::TriggerCaptureNextFrame();
                // The task will run on the next frame.
                nxs::Engine::Instance().GetTaskScheduler()->ScheduleTask(
                    nxs::NewRef<nxs::OneshotTask>([]() {
                        // End RenderDoc capture if it was active for this frame
                        RenderDocCapture::EndCaptureIfActive();
                    }),
                    nxs::TaskScheduler::UpdatePhase::PostRender
                );
                return Console::Error::None;
            }, "Capture the next frame for GPU profiling using RenderDoc."
        );
        
        static ConsoleCommand s_logEnableCommand(
            "logEnable", [](const Array<std::string>& args) {
                if (args.size() < 2) {
                    return Console::Error::InvalidParam;
                }
                if (auto result = StrUtil::ParseBool(args[1]); result.has_value())
                {
                    nxs::LogDispatcher::Instance().EnableCategory(args[0], result.value());
                }
                return Console::Error::None;
            }, "Terminate the application."
        );
        
        static ConsoleCommand s_exitCommand(
            "exit", [](const Array<std::string>&) {
                Application::RequestQuit();
                return Console::Error::None;
            }, "Terminate the application."
        );
    }
}
