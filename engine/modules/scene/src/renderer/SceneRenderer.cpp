//
// Created by nutta on 7/25/2025.
//
#include "nexus/scene/renderer/SceneRenderer.h"
#include "nexus/container/Container.h"

#include <format>
#include <algorithm>
#include <array>
#include <cmath>

#include "nexus/debug/Logger.h"
#include "nexus/graphics/debug/Gizmos.h"
#include "nexus/graphics/RenderSystem.h"
#include "nexus/graphics/RenderCommand.h"
#include "nexus/graphics/RenderTarget.h"
#include "nexus/graphics/GpuResourceFactory.h"
#include "nexus/graphics/GraphicsProfiler.h"
#include "nexus/graphics/Shader.h"
#include "nexus/graphics/GpuProgram.h"
#include "nexus/graphics/VertexBuffer.h"
#include "nexus/graphics/IndexBuffer.h"
#include "nexus/memory/BorrowBuffer.h"
#include "nexus/scene/Scene.h"
#include "nexus/math/Math.h"
#include "nexus/task/TaskScheduler.h"
#include "nexus/task/RepeatTask.h"

#include "tracy/Tracy.hpp"

USING_NAMESPACE_NXS;

DEFINE_LOG(SceneRenderer);

struct SceneRenderer::ViewPasses
{
    const ISceneView* view;
    ViewContext viewCtx;
    Array<RenderPass*> passes;
};

SceneRenderer::SceneRenderer()
{
}

SceneRenderer::~SceneRenderer()
{
    m_viewportResizeConnection.disconnect();
}

bool SceneRenderer::Init(const IGpuResourceFactory* factory, RenderSystem& rs)
{
    if (m_initialized) return true;

    Shader screenShader("_Screen", 0);
    constexpr auto vertexSource = R"(
        #version 330 core
        layout (location = 0) in vec2 aPosition;
        out vec2 vScreenUv;
        void main()
        {
            vScreenUv = aPosition * 0.5 + 0.5;
            gl_Position = vec4(aPosition, 0.0, 1.0);
        }
    )";
    constexpr auto fragmentSource = R"(
        #version 330 core
        in vec2 vScreenUv;
        uniform sampler2D _ScreenTexture;
        uniform float _Exposure;
        out vec4 FragColor;
        void main()
        {
            vec3 hdrColor = texture(_ScreenTexture, vScreenUv).rgb;
            vec3 exposed = hdrColor * _Exposure;
            // reinhard tone mapping
            vec3 mapped = exposed / (exposed + vec3(1.0));
            // gamma correction 
            const float gamma = 2.2;
            mapped = pow(mapped, vec3(1.0 / gamma));
            FragColor = vec4(mapped, 1.0);
        }
    )";
    if (!screenShader.CompileFromSource(
        *factory,
        vertexSource,
        fragmentSource,
        ""))
    {
        return false;
    }
    m_screenShader = screenShader.GetGpuProgram();

    static std::array<float, 6> fullscreenVertices = {
        -1.0f, -1.0f,
         3.0f, -1.0f,
        -1.0f,  3.0f,
    };
    static std::array<uint32_t, 3> fullscreenIndices = { 0, 1, 2 };

    m_screenVertexBuffer = factory->CreateVertexBuffer();
    m_screenVertexBuffer->Begin()
        .SetVertices(NewRef<BorrowBuffer>(fullscreenVertices))
        .SetUsage(BufferUsage::StaticDraw)
        .AddAttribute(VertexAttribute::VertexPosition2D)
        .Build();

    m_screenIndexBuffer = factory->CreateIndexBuffer();
    m_screenIndexBuffer->Begin()
        .SetIndices(NewRef<BorrowBuffer>(fullscreenIndices),
            FrontFace::CounterClockWise)
        .SetUsage(BufferUsage::StaticDraw)
        .SetDrawMode(DrawMode::Triangle)
        .Build();

    for (auto& [queue, pass] : m_passesByQueue)
    {
        if (!pass->Init(*factory)) return false;
    }

    for (auto& [queue, pass] : m_perFramePasses)
    {
        if (!pass->Init(*factory)) return false;
    }

    m_viewportResizeConnection = rs.onViewportResize.connect(&SceneRenderer::OnViewportResize, this);
    m_gpuResourceFactory = factory;
    m_initialized = true;
    const auto& config = rs.GetGraphicsConfig();
    CreateOffscreenBuffer(config.screenWidth, config.screenHeight);

    m_taskScheduler = NewRef<TaskScheduler>();
    m_taskScheduler->ScheduleTask(NewRef<RepeatTask>(-1, [&]() {
        GatherViewInfos();
        return true;
    }), TaskScheduler::UpdatePhase::PostUpdate, TaskScheduler::TaskQueue::WorkerThread);
    return true;
}

void SceneRenderer::BeginFrame(const Scene& scene)
{
    m_sceneCtx.Clear();
    m_sceneCtx.scene = &scene;

    for (auto& [queue, pass] : m_passesByQueue)
    {
        pass->BeginFrame(m_sceneCtx);
    }
    for (auto& [queue, pass] : m_perFramePasses)
    {
        pass->BeginFrame(m_sceneCtx);
    }
}

void SceneRenderer::Render(RenderSystem &rs)
{
    NXS_ASSERT_MSG(m_initialized, "Scene renderer hasn't been initialized!!");

    ZoneScopedN("SceneRenderer_Render");
    if (!m_sceneCtx.scene) {
        LOG_WARNING(LogSceneRenderer, "m_sceneCtx.scene is null! Did you forget to call BeginFrame?");
        return;
    }

    const Scene &scene = *m_sceneCtx.scene;
    for (auto& [queue, pass] : m_perFramePasses)
    {
        if (pass->targetType != RenderTargetType::Offscreen && m_screenBuffer) {
            m_screenBuffer->Bind(rs);
        }

        const uint32_t id = TracySectionEnter("%s", pass->name.c_str());
        pass->Begin(rs, m_sceneCtx);
        pass->Render(rs, m_sceneCtx);
        pass->End(rs, m_sceneCtx);
        TracySectionLeave(id);

        if (pass->targetType != RenderTargetType::Offscreen && m_screenBuffer) {
            m_screenBuffer->Unbind(rs);
        }
    }

    Array<RenderCommand> commands;
    commands.reserve(1024);

    for (const auto& viewPasses : m_views)
    {
        const auto& viewCtx = viewPasses.viewCtx;
        if (viewCtx.target) {
            viewCtx.target->Bind(rs);
        }
        else if (m_screenBuffer) {
            m_screenBuffer->Bind(rs);
        }

        viewCtx.ClearView(*rs.GetRenderInterface());

        for (auto* pass : viewPasses.passes)
        {
            const uint32_t id = TracySectionEnter("%s", pass->name.c_str());
            pass->Begin(rs, m_sceneCtx);
            pass->Render(rs, viewCtx, m_sceneCtx);
            pass->End(rs, m_sceneCtx);
            TracySectionLeave(id);
        }

        if (viewCtx.target) {
            viewCtx.target->Unbind(rs);
        }
        else if (m_screenBuffer) {
            m_screenBuffer->Unbind(rs);
        }
    }

    RenderToScreen(rs);
}

void SceneRenderer::RenderToScreen(RenderSystem& rs)
{
    if (!m_screenBuffer || !m_screenShader ||
        !m_screenVertexBuffer || !m_screenIndexBuffer)
    {
        return;
    }

    const auto renderInterface = rs.GetRenderInterface();
    const bool framebufferSRGBSupported =
        renderInterface->IsFramebufferSRGBSupported();
    renderInterface->SetFramebufferSRGB(false);
    const auto& config = rs.GetGraphicsConfig();
    renderInterface->SetViewport(0, 0, config.screenWidth, config.screenHeight);

    PipelineState screenState;
    screenState.depthTest = false;
    screenState.depthWrite = false;
    screenState.stencilTest = false;
    screenState.overrideBlendMode = BlendMode::None;
    screenState.cullMode = PolygonFacing::None;
    screenState.frontFace = FrontFace::CounterClockWise;
    screenState.globalShader = m_screenShader;
    renderInterface->ApplyPipelineState(screenState);

    m_screenShader->Bind();
    m_screenShader->SetUniformTexture2D(
        "_ScreenTexture",
        m_screenBuffer->GetColorTextureProxy(),
        0);
    auto mainView = ISceneView::GetMainView();
    m_screenShader->SetUniformFloat("_Exposure", mainView ? mainView->GetExposure() : 1.0f);

    m_screenVertexBuffer->Bind();
    rs.DrawIndexed(m_screenIndexBuffer);
    m_screenVertexBuffer->Unbind();
    m_screenShader->Unbind();
    renderInterface->SetFramebufferSRGB(framebufferSRGBSupported);
}

void SceneRenderer::CreateOffscreenBuffer(int32_t width, int32_t height)
{
    if (!m_initialized || !m_gpuResourceFactory) return;

    auto desc = TextureDescription {
        .width = width,
        .height = height,
        .format = PixelFormat::RGBA_16F,
        .componentType = DataType::Float,
        .colorSpace = TextureColorSpace::Linear,
        .wrapModeS = TextureWrapMode::ClampToEdge,
        .wrapModeT = TextureWrapMode::ClampToEdge,
        .filterMin = TextureFilterMode::LinearMipmapLinear,
        .filterMag = TextureFilterMode::Linear,
        .numMips = Math::ComputeMaxMipLevel(width, height),
    };

    m_screenBuffer.reset();
    m_screenBuffer = m_gpuResourceFactory->CreateRenderTarget(desc);
    if (!m_screenBuffer || !m_screenBuffer->GetColorTextureProxy())
    {
        m_screenBuffer.reset();
        return;
    }
}

void SceneRenderer::OnViewportResize(uint32_t w, uint32_t h)
{
    const uint32_t oldWidth = m_screenBuffer ? m_screenBuffer->GetWidth() : 0;
    const uint32_t oldHeight = m_screenBuffer ? m_screenBuffer->GetHeight() : 0;

    if (oldWidth == w && oldHeight == h) return;

    CreateOffscreenBuffer(INT_CAST(w), INT_CAST(h));
}

void SceneRenderer::GatherViewInfos()
{
    ZoneScopedN("SceneRenderer_GatherViewInfos");
    std::lock_guard lock(m_mutex);

    if (!m_sceneCtx.scene) return;
    const Scene& scene = *m_sceneCtx.scene;

    m_views.clear();
    for (const auto view : ISceneView::GetViewRegistry())
    {
        const auto* node = view->GetViewNode();
        if (node && (!node->IsActive() || node->GetRegistry() != scene.GetRegistry())) continue;

        auto viewCtx = view->CreateViewContext(scene);
        ViewPasses viewPasses {
            view,
            viewCtx,
        };

        const auto& renderProfile = viewCtx.profile;
        const auto addPass = [&](RenderPassQueue queue, bool selected) {
            if (!selected) return;
            const auto itr = m_passesByQueue.find(queue);
            if (itr != m_passesByQueue.end() && itr->second->enabled) {
                viewPasses.passes.emplace_back(itr->second.get());
            }
        };
        addPass(RenderPassQueue::DepthFill, renderProfile.depthFill);
        addPass(RenderPassQueue::Opaque, !renderProfile.IsCull(CullingFlags::Opaque));
        addPass(RenderPassQueue::Environment, !renderProfile.IsCull(CullingFlags::Environment));
        addPass(RenderPassQueue::Alpha, !renderProfile.IsCull(CullingFlags::Alpha));
        addPass(RenderPassQueue::Overlay, !renderProfile.IsCull(CullingFlags::Overlay));
        std::ranges::sort(viewPasses.passes, [](const RenderPass* a, const RenderPass* b) {
            return a->priority < b->priority;
        });
        m_views.push_back(viewPasses);
    }
}