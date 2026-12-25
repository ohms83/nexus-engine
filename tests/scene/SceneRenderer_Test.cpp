#include "nexus/Nexus.h"
#include "gtest/gtest.h"
#include "nexus/scene/renderpass/ShadowPass.h"

#include "helpers/TestRenderingInterface.h"

#include <thread>
#include <tuple>

using namespace nxs;

class CountingSceneView final : public SceneNode, public ISceneView
{
public:
    explicit CountingSceneView(Ref<entt::registry> registry, std::string name)
        : SceneNode(std::move(registry), std::move(name))
    {
    }

    NODISCARD Frustum GetViewFrustum() const override { return Frustum(); }
    NODISCARD glm::mat4 GetViewMatrix() const override { return glm::mat4(1.0f); }
    NODISCARD glm::mat4 GetProjectionMatrix() const override { return glm::mat4(1.0f); }
    NODISCARD glm::mat4 GetViewProjectionMatrix() const override { return glm::mat4(1.0f); }
    NODISCARD Ref<RenderTarget> GetRenderTarget() const override { return nullptr; }
    NODISCARD float GetExposure() const override { return exposure; }
    void SetRenderTarget(Ref<RenderTarget>) override {}

    NODISCARD ViewContext CreateViewContext(const Scene&) const override
    {
        ++visibilityCalls;
        ViewContext context{};
        context.view = this;
        context.profile = profile;
        context.profile.clearFlags = ClearFlags::Color | ClearFlags::Depth;
        context.viewMatrix = context.projectionMatrix = context.viewProjectionMatrix = glm::mat4(1.0f);
        context.exposure = exposure;
        context.visibleNodes = visibleNodes;
        return context;
    }

    mutable uint32_t visibilityCalls = 0;
    RenderProfile profile;
    Array<SceneNode*> visibleNodes;
    float exposure = 1.0f;
};

namespace
{
    class FailedInitPass final : public RenderPass
    {
    public:
        bool Init(const IGpuResourceFactory& factory) override { return false; }
    };

    class CountingRenderer final : public SceneRenderer
    {
    public:
        explicit CountingRenderer(bool fails)
        {
            if (fails) RegisterRenderPass(RenderPassQueue::Opaque, NewRef<FailedInitPass>());
        }

        void Render(RenderSystem&) override { ++renders; }
        int renders = 0;
    };

    class ShadowTestProgram final : public FakeGpuProgram
    {
    public:
        void Bind() override {}
        void Unbind() override {}
        bool SetUniformInt(const std::string& name, int32_t value) override
        {
            ints[name] = value;
            ++intCalls[name];
            return true;
        }
        bool SetUniformFloat(const std::string& name, float value) override
        {
            floats[name] = value;
            return true;
        }
        bool SetUniformVector(const std::string& name, const glm::vec3& value) override
        {
            vectors[name] = value;
            return true;
        }
        bool SetUniformMatrix(const std::string& name, const glm::mat4& value, bool) override
        {
            matrices[name] = value;
            if (name == "_LightSpaceMatrix") lightSpaceMatrices.push_back(value);
            return true;
        }
        bool SetUniformTexture2D(const std::string& name, Ref<const TextureProxy>, int32_t unit) override
        {
            textureUnits[name] = unit;
            ++texture2DCalls[name];
            return true;
        }
        bool SetUniformTextureCube(const std::string& name, Ref<const TextureProxy>, int32_t unit) override
        {
            textureUnits[name] = unit;
            return true;
        }

        std::unordered_map<std::string, int32_t> ints;
        std::unordered_map<std::string, int> intCalls;
        std::unordered_map<std::string, glm::mat4> matrices;
        Array<glm::mat4> lightSpaceMatrices;
        std::unordered_map<std::string, int32_t> textureUnits;
        std::unordered_map<std::string, int> texture2DCalls;
        std::unordered_map<std::string, float> floats;
        std::unordered_map<std::string, glm::vec3> vectors;
    };

    class ShadowTestFactory final : public FakeGpuResourceFactory
    {
    public:
        Ref<GpuProgram> CreateGpuProgram() const override
        {
            program = NewRef<ShadowTestProgram>();
            if (!pointProgram) pointProgram = program;
            return program;
        }
        mutable Ref<ShadowTestProgram> program;
        mutable Ref<ShadowTestProgram> pointProgram;
    };

    class ShadowTestRendering final : public FakeRendering
    {
    public:
        void ClearDepth(float depth) override
        {
            ++depthClears;
            clearDepths.push_back(depth);
            drawsAtClear.push_back(draws);
        }
        void DrawIndexed(const Ref<IndexBuffer> buffer) override
        {
            ++draws;
            if (program)
            {
                drawStates.emplace_back(buffer.get(), program->ints["_HasDiffuseMap"],
                    program->ints["_HasOpacityMap"]);
                drawModels.push_back(program->matrices["_Model"]);
            }
        }
        Ref<ShadowTestProgram> program;
        int draws = 0;
        int depthClears = 0;
        Array<float> clearDepths;
        Array<int> drawsAtClear;
        Array<std::tuple<const IndexBuffer*, int32_t, int32_t>> drawStates;
        Array<glm::mat4> drawModels;
    };

    class ThreadTrackingMesh final : public Mesh
    {
    public:
        explicit ThreadTrackingMesh(std::thread::id& destroyedOn) : destroyedOn(destroyedOn) {}
        ~ThreadTrackingMesh() override { destroyedOn = std::this_thread::get_id(); }

    private:
        std::thread::id& destroyedOn;
    };

    class ThreadTrackingPartition final : public DefaultScenePartition
    {
    public:
        void Query(const Sphere& sphere, HashSet<SceneNode*>& nodes, QueryInfo* info = nullptr) const override
        {
            queryThread = std::this_thread::get_id();
            DefaultScenePartition::Query(sphere, nodes, info);
        }

        mutable std::thread::id queryThread;
    };

    class LightParamsTestPass final : public RenderPass
    {
    public:
        using RenderPass::SetDirectLightParams;
        using RenderPass::SetPointLightParams;
        using RenderPass::SetShadowMapParams;
    };

    class ViewTestProgram final : public GpuProgram
    {
    public:
        void Bind() override {}
        bool IsBinding() const override { return false; }
        bool SetUniformInt(const std::string&, int32_t) override { return true; }
        bool SetUniformFloat(const std::string&, float) override { return true; }
        bool SetUniformVector(const std::string&, const glm::vec3&) override { return true; }
        bool SetUniformMatrix(const std::string&, const glm::mat4&, bool) override { return true; }

    private:
        int32_t FindUniform_Internal(const std::string&) const override { return -1; }
    };

    class ViewTestRendering final : public FakeRendering
    {
    public:
        void ClearBuffer(const Color4F&, float) override
        {
            ++clears;
            clearMasksValid &= GetDepthWrite() && glm::all(glm::equal(GetColorMask(), glm::bvec4(true)));
        }
        void DrawIndexed(const Ref<IndexBuffer>) override
        {
            drawMasks.push_back(GetColorMask());
        }
        int clears = 0;
        bool clearMasksValid = true;
        Array<glm::bvec4> drawMasks;
    };

    class ViewTestPass final : public RenderPass
    {
    public:
        bool IsPassFiltered(Ref<const Mesh> mesh) const override
        {
            return mesh->GetMaterial()->blendMode == BlendMode::None;
        }
        void AppendCommands(RenderSystem&, const Array<SceneNode*>&, Array<RenderCommand>& commands) const override
        {
            ++appendCalls;
            if (appendedMesh)
            {
                RenderCommand command{};
                command.material = appendedMesh->GetMaterial();
                command.vertexBuffer = appendedMesh->GetVertexBuffer();
                command.indexBuffer = appendedMesh->GetIndexBuffer();
                command.modelMatrix = glm::mat4x3(1.0f);
                commands.push_back(command);
            }
        }
        Ref<Mesh> appendedMesh;
        mutable int appendCalls = 0;
    };

    Ref<Mesh> MakeShadowTestMesh(const Ref<Material>& material)
    {
        auto mesh = NewRef<Mesh>("test");
        mesh->SetMaterial(material);
        mesh->SetSphere(Sphere(glm::vec3(0.0f), 1.0f));
        mesh->SetVertexBuffer(NewRef<FakdeVertexBuffer>());
        mesh->SetIndexBuffer(NewRef<FakeIndexBuffer>());
        return mesh;
    }

    /**
     * @brief A convenient scene renderer that perform all the preparation
     * steps in the main thread. This is mainly used for testing any other 
     * rendering processes that doesn't require the preparation steps to
     * be concurrent.
     * 
     */
    class SynchrohousSceneRenderer : public SceneRenderer
    {
    public:
        using Base = SceneRenderer;
        bool Init(const IGpuResourceFactory* factory, RenderSystem& rs) override
        {
            bool ok = Base::Init(factory, rs);
            GetScheduler()->RemoveAllPendingTasks();
            return ok;
        }

        void Render(RenderSystem& rs) override
        {
            GatherViewInfos();
            Base::Render(rs);
        }
    };
}

TEST(RenderSystemTest, UsesRenderingInterfaceConfigAndTracksResize)
{
    class ConfiguredRendering final : public FakeRendering
    {
    public:
        ConfiguredRendering()
        {
            m_config.api = GraphicsAPI::OpenGL;
            m_config.screenWidth = 1280;
            m_config.screenHeight = 720;
            m_config.vsync = true;
        }

        void OnResize(uint32_t, uint32_t) override {}
    };

    auto rendering = NewRef<ConfiguredRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    EXPECT_EQ(renderSystem.GetRenderInterface(), rendering);
    EXPECT_EQ(renderSystem.GetGraphicsConfig().api, GraphicsAPI::OpenGL);
    EXPECT_EQ(renderSystem.GetGraphicsConfig().screenWidth, 1280);
    EXPECT_EQ(renderSystem.GetGraphicsConfig().screenHeight, 720);
    EXPECT_TRUE(renderSystem.GetGraphicsConfig().vsync);

    renderSystem.OnResize(640, 480);
    EXPECT_EQ(renderSystem.GetGraphicsConfig().screenWidth, 640);
    EXPECT_EQ(renderSystem.GetGraphicsConfig().screenHeight, 480);
    EXPECT_TRUE(renderSystem.GetGraphicsConfig().vsync);
}

TEST(SceneRendererTest, ExecutesSelectedPassesPerViewWithFreshCommandsAndClearMasks)
{
    auto scene = NewRef<Scene>("scene");
    auto first = scene->EmplaceChild<CountingSceneView>("first");
    auto second = scene->EmplaceChild<CountingSceneView>("second");
    auto inactive = scene->EmplaceChild<CountingSceneView>("inactive");
    inactive->Activate(false);
    auto otherScene = NewRef<Scene>("other");
    auto foreign = otherScene->EmplaceChild<CountingSceneView>("foreign");
    auto material = NewRef<Material>("opaque", 1);
    auto mesh = scene->EmplaceChild<SceneNode>("mesh");
    mesh->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(material));
    first->visibleNodes.push_back(mesh.get());
    second->visibleNodes.push_back(mesh.get());

    auto depth = NewRef<ViewTestPass>();
    auto opaque = NewRef<ViewTestPass>();
    first->profile.depthFill = true;
    second->profile.depthFill = true;
    second->profile.culling = CullingFlags::Opaque;
    depth->pipelineState.colorMask = glm::bvec4(false);
    depth->pipelineState.depthWrite = false;
    opaque->pipelineState.colorMask = glm::bvec4(true);
    depth->pipelineState.globalShader = NewRef<ViewTestProgram>();
    opaque->pipelineState.globalShader = NewRef<ViewTestProgram>();
    int depthBegins = 0, depthEnds = 0, opaqueBegins = 0, opaqueEnds = 0;
    depth->onBegin = [&](RenderSystem&, SceneRenderingContext&) { ++depthBegins; };
    depth->onEnd = [&](RenderSystem&, SceneRenderingContext&) { ++depthEnds; };
    opaque->onBegin = [&](RenderSystem&, SceneRenderingContext&) { ++opaqueBegins; };
    opaque->onEnd = [&](RenderSystem&, SceneRenderingContext&) { ++opaqueEnds; };

    auto rendering = NewRef<ViewTestRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    SynchrohousSceneRenderer renderer;
    renderer.RegisterRenderPass(RenderPassQueue::DepthFill, depth);
    renderer.RegisterRenderPass(RenderPassQueue::Opaque, opaque);
    renderer.Init(&factory, renderSystem);
    renderer.BeginFrame(*scene);
    renderer.Render(renderSystem);
    renderer.Render(renderSystem);

    EXPECT_EQ(first->visibilityCalls, 2u);
    EXPECT_EQ(second->visibilityCalls, 2u);
    EXPECT_EQ(inactive->visibilityCalls, 0u);
    EXPECT_EQ(foreign->visibilityCalls, 0u);
    EXPECT_EQ(rendering->clears, 4);
    EXPECT_TRUE(rendering->clearMasksValid);
    EXPECT_EQ(depthBegins, 4);
    EXPECT_EQ(depthEnds, 4);
    EXPECT_EQ(opaqueBegins, 2);
    EXPECT_EQ(opaqueEnds, 2);
    ASSERT_EQ(rendering->drawMasks.size(), 6u);
    for (size_t i = 0; i < rendering->drawMasks.size(); ++i)
        EXPECT_TRUE(glm::all(glm::equal(rendering->drawMasks[i], glm::bvec4(i % 3 == 1))));
}

TEST(SceneRendererTest, EmptyViewStillRunsPassLifecycle)
{
    auto scene = NewRef<Scene>("scene");
    auto view = scene->EmplaceChild<CountingSceneView>("empty");
    auto pass = NewRef<ViewTestPass>();
    pass->appendedMesh = MakeShadowTestMesh(NewRef<Material>("overlay", 1));
    pass->pipelineState.globalShader = NewRef<ViewTestProgram>();
    int begins = 0, ends = 0;
    pass->onBegin = [&](RenderSystem&, SceneRenderingContext&) { ++begins; };
    pass->onEnd = [&](RenderSystem&, SceneRenderingContext&) { ++ends; };
    SynchrohousSceneRenderer renderer;
    renderer.RegisterRenderPass(RenderPassQueue::Opaque, pass);
    auto rendering = NewRef<ViewTestRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    renderer.Init(&factory, renderSystem);
    renderer.BeginFrame(*scene);
    renderer.Render(renderSystem);
    EXPECT_EQ(begins, 1);
    EXPECT_EQ(ends, 1);
    EXPECT_EQ(pass->appendCalls, 1);
    EXPECT_EQ(rendering->drawMasks.size(), 1u);
}

TEST(SceneRendererTest, DisabledPassDoesNotRun)
{
    auto scene = NewRef<Scene>("scene");
    scene->EmplaceChild<CountingSceneView>("view");
    auto pass = NewRef<ViewTestPass>();
    pass->enabled = false;
    SynchrohousSceneRenderer renderer;
    renderer.RegisterRenderPass(RenderPassQueue::Opaque, pass);
    auto rendering = NewRef<ViewTestRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);

    renderer.Init(&factory, renderSystem);
    renderer.Render(renderSystem);

    EXPECT_EQ(pass->appendCalls, 0);
    EXPECT_TRUE(rendering->drawMasks.empty());
}

TEST(SceneRendererTest, RenderProfileSelectsPassesInQueueOrder)
{
    auto scene = NewRef<Scene>("scene");
    auto view = scene->EmplaceChild<CountingSceneView>("view");
    SynchrohousSceneRenderer renderer;
    Array<RenderPassQueue> executed;
    auto registerPass = [&](RenderPassQueue queue) {
        auto pass = NewRef<ViewTestPass>();
        pass->onBegin = [&, queue](RenderSystem&, SceneRenderingContext&) { executed.push_back(queue); };
        renderer.RegisterRenderPass(queue, pass);
        return pass;
    };
    auto overlay = registerPass(RenderPassQueue::Overlay);
    auto alpha = registerPass(RenderPassQueue::Alpha);
    registerPass(RenderPassQueue::Opaque);
    registerPass(RenderPassQueue::DepthFill);
    auto rendering = NewRef<ViewTestRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);

    view->profile.depthFill = true;
    renderer.Init(&factory, renderSystem);
    renderer.BeginFrame(*scene);
    renderer.Render(renderSystem);
    EXPECT_EQ(executed, (Array<RenderPassQueue>{
        RenderPassQueue::DepthFill, RenderPassQueue::Opaque,
        RenderPassQueue::Alpha, RenderPassQueue::Overlay}));

    executed.clear();
    view->profile.depthFill = false;
    view->profile.culling = static_cast<CullingFlags>(
        static_cast<uint32_t>(CullingFlags::Opaque) | static_cast<uint32_t>(CullingFlags::Alpha));
    renderer.BeginFrame(*scene);
    renderer.Render(renderSystem);
    EXPECT_EQ(executed, (Array<RenderPassQueue>{RenderPassQueue::Overlay}));

    executed.clear();
    view->profile.culling = CullingFlags::None;
    alpha->enabled = false;
    overlay->enabled = false;
    renderer.Render(renderSystem);
    EXPECT_EQ(executed, (Array<RenderPassQueue>{RenderPassQueue::Opaque}));
}

TEST(SceneRendererTest, RendersVisibleMeshThroughSceneCamera)
{
    auto scene = NewRef<Scene>("scene");
    auto camera = scene->EmplaceChild<Camera>("camera");
    camera->SetPosition({0.0f, 0.0f, 5.0f});
    camera->LookAt(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    camera->SetProjection(60.0f, 800.0f, 600.0f, 0.1f, 100.0f);
    auto mesh = scene->EmplaceChild<SceneNode>("mesh");
    mesh->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("opaque", 1)));

    auto pass = NewRef<ViewTestPass>();
    pass->pipelineState.globalShader = NewRef<ViewTestProgram>();
    auto rendering = NewRef<ViewTestRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    SynchrohousSceneRenderer renderer;
    renderer.Init(&factory, renderSystem);
    renderer.RegisterRenderPass(RenderPassQueue::Opaque, pass);
    renderer.BeginFrame(*scene);
    renderer.Render(renderSystem);

    EXPECT_EQ(rendering->clears, 1);
    EXPECT_EQ(rendering->drawMasks.size(), 1u);
}

TEST(SceneRendererTest, CameraExposureFlowsIntoViewContext)
{
    auto scene = NewRef<Scene>("scene");
    auto camera = scene->EmplaceChild<Camera>("camera");
    camera->SetExposure(1.75f);

    const ViewContext context = camera->CreateViewContext(*scene);

    EXPECT_FLOAT_EQ(context.exposure, 1.75f);
    EXPECT_FLOAT_EQ(camera->GetExposure(), 1.75f);

    camera->SetExposure(-1.0f);
    EXPECT_FLOAT_EQ(camera->GetExposure(), 0.001f);
}

TEST(SceneRendererTest, ViewportResizeConnectionFollowsRendererLifetime)
{
    auto rendering = NewRef<FakeRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);

    {
        CountingRenderer renderer(false);
        ASSERT_TRUE(renderer.Init(&factory, renderSystem));
        EXPECT_EQ(renderSystem.onViewportResize.slot_count(), 1u);
        ASSERT_TRUE(renderer.Init(&factory, renderSystem));
        EXPECT_EQ(renderSystem.onViewportResize.slot_count(), 1u);
        renderSystem.onViewportResize(640u, 480u);
    }

    EXPECT_EQ(renderSystem.onViewportResize.slot_count(), 0u);

    CountingRenderer failing(true);
    EXPECT_FALSE(failing.Init(&factory, renderSystem));
    EXPECT_EQ(renderSystem.onViewportResize.slot_count(), 0u);
}

TEST(SceneRendererTest, InactiveAncestorExcludesCameraAndLight)
{
    auto scene = NewRef<Scene>("scene");
    auto parent = scene->EmplaceChild<SceneNode>("parent");
    parent->EmplaceChild<Camera>("camera");
    parent->EmplaceChild<DirectionalLight>("light");
    auto pass = NewRef<ViewTestPass>();
    auto rendering = NewRef<ViewTestRendering>();
    FakeGpuResourceFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    SynchrohousSceneRenderer renderer;
    renderer.RegisterRenderPass(RenderPassQueue::Opaque, pass);
    auto program = NewRef<ShadowTestProgram>();
    LightParamsTestPass lightParamsPass;

    renderer.Init(&factory, renderSystem);
    renderer.BeginFrame(*scene);
    renderer.Render(renderSystem);
    EXPECT_EQ(pass->appendCalls, 1);
    lightParamsPass.SetDirectLightParams(*program, *scene);
    EXPECT_EQ(program->ints["_NumDirectLight"], 1);

    parent->Activate(false);
    renderer.Render(renderSystem);
    EXPECT_EQ(pass->appendCalls, 1);
    lightParamsPass.SetDirectLightParams(*program, *scene);
    EXPECT_EQ(program->ints["_NumDirectLight"], 0);
}

TEST(SceneRendererShadowTest, SelectsEnabledLightAndUpdatesPassParameters)
{
    auto scene = NewRef<Scene>("shadow");
    auto disabledLight = scene->EmplaceChild<DirectionalLight>("disabled");
    disabledLight->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);
    disabledLight->Properties().canCastShadows = false;
    auto light = scene->EmplaceChild<DirectionalLight>("enabled");
    light->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);

    auto material = NewRef<Material>("shadow", 1);
    material->castShadow = true;
    auto caster = scene->EmplaceChild<SceneNode>("caster");
    caster->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(material));

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext context{ .scene = scene.get() };

    pass.Begin(renderSystem, context);
    pass.Render(renderSystem, context);
    pass.End(renderSystem, context);

    EXPECT_EQ(rendering->draws, 1);
    ASSERT_EQ(context.shadowMaps.size(), 1u);
    EXPECT_NE(context.shadowMaps.front().shadowBuffer, nullptr);
    ASSERT_NE(factory.program, nullptr);
    EXPECT_TRUE(factory.program->matrices.contains("_LightSpaceMatrix"));
    EXPECT_TRUE(factory.program->matrices.contains("_Model"));

    LightParamsTestPass lightParamsPass;
    lightParamsPass.SetDirectLightParams(
        *factory.program,
        *scene,
        context.shadowMaps.front().lightId);
    lightParamsPass.SetShadowMapParams(*factory.program, context);
    int32_t expectedShadowLightIndex = 0;
    for (const auto view = scene->GetRegistry()->view<const SceneNodeComponent, const DirectLightComponent>();
         const auto& [entity, nodeComponent, directLight] : view.each())
    {
        const auto* node = SceneNode::FindNode(nodeComponent.id);
        if (!node || !node->IsActive()) continue;
        if (nodeComponent.id == context.shadowMaps.front().lightId) break;
        ++expectedShadowLightIndex;
    }
    EXPECT_EQ(factory.program->ints["_ShadowLightIndex"], expectedShadowLightIndex);
    const int32_t otherLightIndex = 1 - expectedShadowLightIndex;
    const auto selectedUniform = std::format("_DirectLights[{}].properties.castShadow", expectedShadowLightIndex);
    const auto otherUniform = std::format("_DirectLights[{}].properties.castShadow", otherLightIndex);
    ASSERT_TRUE(factory.program->ints.contains(selectedUniform));
    ASSERT_TRUE(factory.program->ints.contains(otherUniform));
    EXPECT_EQ(factory.program->ints.at(selectedUniform), 1);
    EXPECT_EQ(factory.program->ints.at(otherUniform), 0);
    EXPECT_EQ(factory.program->ints["_HasShadowMap"], 1);
}

TEST(SceneRendererShadowTest, ScheduledDirectionalPreparationUsesEachLightMatrix)
{
    auto scene = NewRef<Scene>("shadow");
    auto first = scene->EmplaceChild<DirectionalLight>("first");
    first->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);
    auto second = scene->EmplaceChild<DirectionalLight>("second");
    second->Direction() = glm::vec3(-1.0f, 0.0f, 0.0f);
    auto invalid = scene->EmplaceChild<DirectionalLight>("invalid");
    invalid->Direction() = glm::vec3(0.0f);

    auto material = NewRef<Material>("shadow", 1);
    auto caster = scene->EmplaceChild<SceneNode>("caster");
    caster->SetPosition(glm::vec3(50.0f, 0.0f, 0.0f));
    caster->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(material));

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext context{.scene = scene.get()};
    pass.BeginFrame(context);
    TaskScheduler other;
    other.ScheduleTask(NewRef<OneshotTask>([&] { material->castShadow = false; }),
                       TaskScheduler::UpdatePhase::PostUpdate);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();

    // The worker and renderer must use the snapshot gathered before the material changed.
    pass.Begin(renderSystem, context);
    pass.Render(renderSystem, context);
    pass.End(renderSystem, context);

    ASSERT_EQ(context.shadowMaps.size(), 2u);
    ASSERT_EQ(factory.program->lightSpaceMatrices.size(), 2u);
    EXPECT_EQ(rendering->draws, 2);
    for (size_t i = 0; i < context.shadowMaps.size(); ++i)
    {
        const auto& matrix = context.shadowMaps[i].lightSpaceMatrices.front();
        EXPECT_EQ(matrix, factory.program->lightSpaceMatrices[i]);
        const auto clip = matrix * glm::vec4(50.0f, 0.0f, 0.0f, 1.0f);
        EXPECT_LE(std::abs(clip.x / clip.w), 1.0f);
        EXPECT_LE(std::abs(clip.y / clip.w), 1.0f);
        EXPECT_LE(std::abs(clip.z / clip.w), 1.0f);
    }
    EXPECT_NE(context.shadowMaps[0].lightSpaceMatrices.front(),
              context.shadowMaps[1].lightSpaceMatrices.front());

    SceneRenderingContext nextContext{.scene = scene.get()};
    pass.BeginFrame(nextContext);
    TaskScheduler::PostUpdate();
    pass.Begin(renderSystem, nextContext);
    pass.Render(renderSystem, nextContext);
    pass.End(renderSystem, nextContext);
    EXPECT_TRUE(nextContext.shadowMaps.empty());
    EXPECT_EQ(rendering->draws, 2);
}

TEST(SceneRendererShadowTest, PreparedDirectionalDataIsNotUsedForAnotherScene)
{
    auto firstScene = NewRef<Scene>("first");
    auto light = firstScene->EmplaceChild<DirectionalLight>("light");
    light->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);
    auto caster = firstScene->EmplaceChild<SceneNode>("caster");
    caster->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("shadow", 1)));
    auto secondScene = NewRef<Scene>("second");

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext firstContext{.scene = firstScene.get()};
    pass.BeginFrame(firstContext);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();

    SceneRenderingContext secondContext{.scene = secondScene.get()};
    pass.Begin(renderSystem, secondContext);
    pass.Render(renderSystem, secondContext);
    pass.End(renderSystem, secondContext);
    EXPECT_TRUE(secondContext.shadowMaps.empty());
    EXPECT_EQ(rendering->draws, 0);
}

TEST(SceneRendererShadowTest, ReplacingUnrenderedSnapshotReleasesMeshesOnMainThread)
{
    std::thread::id destroyedOn;
    const auto caller = std::this_thread::get_id();
    auto scene = NewRef<Scene>("shadow");
    auto light = scene->EmplaceChild<DirectionalLight>("light");
    light->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);
    auto caster = scene->EmplaceChild<SceneNode>("caster");
    auto mesh = NewRef<ThreadTrackingMesh>(destroyedOn);
    mesh->SetMaterial(NewRef<Material>("shadow", 1));
    mesh->SetSphere(Sphere(glm::vec3(0.0f), 1.0f));
    caster->AddComponent<MeshComponent>()->SetMesh(mesh);

    ShadowTestFactory factory;
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext context{.scene = scene.get()};
    pass.BeginFrame(context);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();

    caster->RemoveComponent<MeshComponent>();
    mesh.reset();
    EXPECT_EQ(destroyedOn, std::thread::id{});
    pass.BeginFrame(context);
    TaskScheduler::PostUpdate();
    EXPECT_EQ(destroyedOn, caller);
}

TEST(SceneRendererShadowTest, ClearsEachDirectionalMapAndTracksAlphaTexturesPerDraw)
{
    auto scene = NewRef<Scene>("shadow");
    for (int i = 0; i < 2; ++i)
    {
        auto light = scene->EmplaceChild<DirectionalLight>(std::format("light{}", i));
        light->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);
    }

    auto diffuse = NewRef<Texture>("diffuse", 1);
    auto opacity = NewRef<Texture>("opacity", 2);
    Array<Ref<Mesh>> meshes;
    for (int i = 0; i < 5; ++i)
    {
        auto material = NewRef<Material>(std::format("material{}", i), i + 1);
        material->castShadow = true;
        if (i == 0 || i >= 3) material->AddTexture(diffuse, TextureType::Diffuse);
        if (i == 2 || i == 4) material->AddTexture(opacity, TextureType::Opacity);
        material->blendMode = i == 0 ? BlendMode::None : BlendMode::Alpha;
        meshes.push_back(MakeShadowTestMesh(material));
        auto node = scene->EmplaceChild<SceneNode>(std::format("caster{}", i));
        node->AddComponent<MeshComponent>()->SetMesh(meshes.back());
    }

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    rendering->program = factory.program;

    for (int frame = 0; frame < 2; ++frame)
    {
        SceneRenderingContext context{ .scene = scene.get() };
        pass.Begin(renderSystem, context);
        pass.Render(renderSystem, context);
        pass.End(renderSystem, context);
        EXPECT_EQ(context.shadowMaps.size(), 2u);
    }

    EXPECT_EQ(rendering->depthClears, 4);
    EXPECT_EQ(rendering->clearDepths, (Array<float>{1.0f, 1.0f, 1.0f, 1.0f}));
    EXPECT_EQ(rendering->drawsAtClear, (Array<int>{0, 5, 10, 15}));
    EXPECT_EQ(factory.program->texture2DCalls["_DiffuseMap"], 4);
    EXPECT_EQ(factory.program->texture2DCalls["_OpacityMap"], 4);
    ASSERT_EQ(rendering->drawStates.size(), 20u);
    for (size_t i = 0; i < rendering->drawStates.size(); ++i)
    {
        const auto& [buffer, hasDiffuse, hasOpacity] = rendering->drawStates[i];
        const size_t meshIndex = i % meshes.size();
        EXPECT_EQ(buffer, meshes[meshIndex]->GetIndexBuffer().get());
        EXPECT_EQ(hasDiffuse, meshIndex >= 3 ? 1 : 0);
        EXPECT_EQ(hasOpacity, meshIndex == 2 || meshIndex == 4 ? 1 : 0);
    }
}

TEST(SceneRendererShadowTest, BatchesPointShadowsAndPreservesPerDrawState)
{
    auto scene = NewRef<Scene>("point shadows");
    scene->SetPartition(nullptr);
    auto view = scene->EmplaceChild<CountingSceneView>("view");
    view->SetAsMainView();
    for (int i = 0; i < 2; ++i)
    {
        scene->EmplaceChild<PointLight>(std::format("point{}", i));
    }

    auto diffuse = NewRef<Texture>("diffuse", 1);
    auto otherDiffuse = NewRef<Texture>("otherDiffuse", 3);
    auto opacity = NewRef<Texture>("opacity", 2);
    Array<Ref<Mesh>> meshes;
    Ref<Material> previousMaterial;
    for (int i = 0; i < 6; ++i)
    {
        auto material = i == 5 ? previousMaterial : NewRef<Material>(std::format("material{}", i), i + 1);
        if (i != 5)
        {
            if (i == 0 || i >= 3)
                material->AddTexture(i == 3 ? otherDiffuse : diffuse, TextureType::Diffuse);
            if (i == 2 || i == 4) material->AddTexture(opacity, TextureType::Opacity);
            material->blendMode = i == 0 ? BlendMode::None : BlendMode::Alpha;
        }
        previousMaterial = material;
        meshes.push_back(MakeShadowTestMesh(material));
        auto node = scene->EmplaceChild<SceneNode>(std::format("caster{}", i));
        node->SetPosition(glm::vec3(static_cast<float>(i), 0.0f, 0.0f));
        node->AddComponent<MeshComponent>()->SetMesh(meshes.back());
    }

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    rendering->program = factory.pointProgram;
    ASSERT_NE(rendering->program, nullptr);

    for (int frame = 0; frame < 2; ++frame)
    {
        SceneRenderingContext context{ .scene = scene.get() };
        pass.Begin(renderSystem, context);
        pass.Render(renderSystem, context);
        pass.End(renderSystem, context);
        ASSERT_EQ(context.shadowMaps.size(), 2u);
        for (const auto& map : context.shadowMaps)
        {
            EXPECT_EQ(map.mapType, TextureKind::TextureCube);
            EXPECT_EQ(map.lightSpaceMatrices.size(), 6u);
        }
    }

    EXPECT_EQ(rendering->clearDepths, (Array<float>{1.0f, 1.0f, 1.0f, 1.0f}));
    EXPECT_EQ(rendering->drawsAtClear, (Array<int>{0, 6, 12, 18}));
    EXPECT_EQ(factory.pointProgram->texture2DCalls["_DiffuseMap"], 12);
    EXPECT_EQ(factory.pointProgram->texture2DCalls["_OpacityMap"], 4);
    EXPECT_EQ(factory.pointProgram->intCalls["_HasDiffuseMap"], 16);
    EXPECT_EQ(factory.pointProgram->intCalls["_HasOpacityMap"], 16);
    ASSERT_EQ(rendering->drawStates.size(), 24u);
    ASSERT_EQ(rendering->drawModels.size(), rendering->drawStates.size());
    std::array<int, 6> drawsPerMesh {};
    for (size_t i = 0; i < rendering->drawStates.size(); ++i)
    {
        const auto& [buffer, hasDiffuse, hasOpacity] = rendering->drawStates[i];
        const auto mesh = std::ranges::find_if(meshes, [indexBuffer = buffer](const auto& candidate) {
            return candidate->GetIndexBuffer().get() == indexBuffer;
        });
        ASSERT_NE(mesh, meshes.end());
        const auto index = static_cast<size_t>(mesh - meshes.begin());
        ++drawsPerMesh[index];
        EXPECT_EQ(hasDiffuse, index == 0 || index >= 3 ? 1 : 0);
        EXPECT_EQ(hasOpacity, index == 2 || index >= 4 ? 1 : 0);
        EXPECT_FLOAT_EQ(rendering->drawModels[i][3].x, static_cast<float>(index));
    }
    EXPECT_EQ(drawsPerMesh, (std::array<int, 6>{4, 4, 4, 4, 4, 4}));
}

TEST(SceneRendererShadowTest, ScheduledPointPreparationUsesSnapshotAndUpdatesNextFrame)
{
    auto scene = NewRef<Scene>("point shadows");
    scene->SetPartition(nullptr);
    auto view = scene->EmplaceChild<CountingSceneView>("view");
    view->SetAsMainView();
    auto light = scene->EmplaceChild<PointLight>("point");
    light->Properties().cutoffRange = 10.0f;
    auto disabled = scene->EmplaceChild<PointLight>("disabled");
    disabled->Properties().canCastShadows = false;
    auto material = NewRef<Material>("near", 1);
    auto nearNode = scene->EmplaceChild<SceneNode>("near");
    nearNode->SetPosition(glm::vec3(2.0f, 0.0f, 0.0f));
    nearNode->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(material));
    auto farNode = scene->EmplaceChild<SceneNode>("far");
    farNode->SetPosition(glm::vec3(30.0f, 0.0f, 0.0f));
    farNode->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("far", 2)));

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    rendering->program = factory.pointProgram;
    SceneRenderingContext context{.scene = scene.get()};
    pass.BeginFrame(context);
    TaskScheduler other;
    other.ScheduleTask(NewRef<OneshotTask>([&] {
        material->castShadow = false;
        nearNode->SetPosition(glm::vec3(4.0f, 0.0f, 0.0f));
        light->Properties().cutoffRange = 3.0f;
    }), TaskScheduler::UpdatePhase::PostUpdate);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();

    pass.Begin(renderSystem, context);
    pass.Render(renderSystem, context);
    pass.End(renderSystem, context);
    ASSERT_EQ(context.shadowMaps.size(), 1u);
    EXPECT_EQ(context.shadowMaps[0].lightId, light->GetId());
    ASSERT_EQ(context.shadowMaps[0].lightSpaceMatrices.size(), 6u);
    ASSERT_EQ(rendering->drawModels.size(), 1u);
    EXPECT_FLOAT_EQ(rendering->drawModels[0][3].x, 2.0f);
    EXPECT_FLOAT_EQ(factory.pointProgram->floats["_FarPlane"], 10.0f);
    for (size_t face = 0; face < 6; ++face) {
        EXPECT_EQ(context.shadowMaps[0].lightSpaceMatrices[face],
                  factory.pointProgram->matrices[std::format("_ShadowMatrices[{}]", face)]);
    }

    SceneRenderingContext nextContext{.scene = scene.get()};
    pass.BeginFrame(nextContext);
    TaskScheduler::PostUpdate();
    pass.Begin(renderSystem, nextContext);
    pass.Render(renderSystem, nextContext);
    pass.End(renderSystem, nextContext);
    EXPECT_TRUE(nextContext.shadowMaps.empty());
    EXPECT_EQ(rendering->draws, 1);
}

TEST(SceneRendererShadowTest, PointPartitionQueryUsesMainThreadAndItsResults)
{
    const auto caller = std::this_thread::get_id();
    auto scene = NewRef<Scene>("point shadows");
    auto view = scene->EmplaceChild<CountingSceneView>("view");
    view->SetAsMainView();
    scene->EmplaceChild<PointLight>("point");
    auto nearNode = scene->EmplaceChild<SceneNode>("near");
    nearNode->SetPosition(glm::vec3(2.0f, 0.0f, 0.0f));
    nearNode->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("near", 1)));
    auto farNode = scene->EmplaceChild<SceneNode>("far");
    farNode->SetPosition(glm::vec3(30.0f, 0.0f, 0.0f));
    farNode->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("far", 2)));
    auto partition = NewRef<ThreadTrackingPartition>();
    scene->SetPartition(partition);

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    rendering->program = factory.pointProgram;
    SceneRenderingContext context{.scene = scene.get()};
    pass.BeginFrame(context);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();
    EXPECT_EQ(partition->queryThread, caller);
    pass.Begin(renderSystem, context);
    pass.Render(renderSystem, context);
    pass.End(renderSystem, context);
    ASSERT_EQ(context.shadowMaps.size(), 1u);
    ASSERT_EQ(rendering->drawModels.size(), 1u);
    EXPECT_FLOAT_EQ(rendering->drawModels[0][3].x, 2.0f);
}

TEST(SceneRendererShadowTest, PreparedPointDataIsNotUsedForAnotherScene)
{
    auto first = NewRef<Scene>("first");
    first->SetPartition(nullptr);
    auto view = first->EmplaceChild<CountingSceneView>("view");
    view->SetAsMainView();
    first->EmplaceChild<PointLight>("first light");
    auto firstCaster = first->EmplaceChild<SceneNode>("first caster");
    firstCaster->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("first", 1)));

    auto second = NewRef<Scene>("second");
    second->SetPartition(nullptr);
    auto secondLight = second->EmplaceChild<PointLight>("second light");
    auto secondCaster = second->EmplaceChild<SceneNode>("second caster");
    secondCaster->AddComponent<MeshComponent>()->SetMesh(
        MakeShadowTestMesh(NewRef<Material>("second", 2)));

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext firstContext{.scene = first.get()};
    pass.BeginFrame(firstContext);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();

    SceneRenderingContext secondContext{.scene = second.get()};
    pass.Begin(renderSystem, secondContext);
    pass.Render(renderSystem, secondContext);
    pass.End(renderSystem, secondContext);
    ASSERT_EQ(secondContext.shadowMaps.size(), 1u);
    EXPECT_EQ(secondContext.shadowMaps.front().lightId, secondLight->GetId());
    EXPECT_EQ(rendering->draws, 1);
}

TEST(SceneRendererShadowTest, ReplacingUnrenderedPointSnapshotReleasesMeshesOnMainThread)
{
    std::thread::id destroyedOn;
    const auto caller = std::this_thread::get_id();
    auto scene = NewRef<Scene>("point shadows");
    scene->SetPartition(nullptr);
    auto view = scene->EmplaceChild<CountingSceneView>("view");
    view->SetAsMainView();
    scene->EmplaceChild<PointLight>("point");
    auto caster = scene->EmplaceChild<SceneNode>("caster");
    auto mesh = NewRef<ThreadTrackingMesh>(destroyedOn);
    mesh->SetMaterial(NewRef<Material>("shadow", 1));
    mesh->SetSphere(Sphere(glm::vec3(0.0f), 1.0f));
    caster->AddComponent<MeshComponent>()->SetMesh(mesh);

    ShadowTestFactory factory;
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext context{.scene = scene.get()};
    pass.BeginFrame(context);
    TaskScheduler::TransferPendingTasks();
    TaskScheduler::PostUpdate();

    caster->RemoveComponent<MeshComponent>();
    mesh.reset();
    EXPECT_EQ(destroyedOn, std::thread::id{});
    pass.BeginFrame(context);
    TaskScheduler::PostUpdate();
    EXPECT_EQ(destroyedOn, caller);
}

TEST(SceneRendererShadowTest, PointLightShadowFlagsUseLightPropertiesUniform)
{
    auto scene = NewRef<Scene>("shadow");
    auto enabledLight = scene->EmplaceChild<PointLight>("enabled");
    auto disabledLight = scene->EmplaceChild<PointLight>("disabled");
    disabledLight->Properties().canCastShadows = false;

    auto program = NewRef<ShadowTestProgram>();
    LightParamsTestPass lightParamsPass;
    lightParamsPass.SetPointLightParams(*program, *scene);

    int32_t index = 0;
    for (const auto view = scene->GetRegistry()->view<const SceneNodeComponent, const PointLightComponent>();
         const auto& [entity, node, light] : view.each())
    {
        const auto* lightNode = SceneNode::FindNode(node.id);
        if (!lightNode || !lightNode->IsActive()) continue;

        const auto uniform = std::format("_PointLights[{}].properties.castShadow", index++);
        ASSERT_TRUE(program->ints.contains(uniform));
        EXPECT_EQ(program->ints.at(uniform), node.id == enabledLight->GetId() ? 1 : 0);
    }
    EXPECT_EQ(index, 2);
}

TEST(SceneRendererShadowTest, PointShadowCubemapTextureUnitsDoNotOverlapDirectionalMap)
{
    auto scene = NewRef<Scene>("shadow");
    auto light0 = scene->EmplaceChild<PointLight>("point0");
    auto light1 = scene->EmplaceChild<PointLight>("point1");

    SceneRenderingContext context{ .scene = scene.get() };
    context.shadowMaps.push_back({
        TextureKind::TextureCube,
        {},
        NewRef<FakeRenderTarget>(),
        light0->GetId()});
    context.shadowMaps.push_back({
        TextureKind::TextureCube,
        {},
        NewRef<FakeRenderTarget>(),
        light1->GetId()});

    auto program = NewRef<ShadowTestProgram>();
    LightParamsTestPass lightParamsPass;
    lightParamsPass.SetShadowMapParams(*program, context);

    EXPECT_EQ(program->textureUnits["_PointShadowMaps[0]"], 16);
    EXPECT_EQ(program->textureUnits["_PointShadowMaps[1]"], 17);
    EXPECT_NE(program->textureUnits["_PointShadowMaps[0]"], 15);
    EXPECT_NE(program->textureUnits["_PointShadowMaps[1]"], 15);

    int32_t index0 = -1;
    int32_t index1 = -1;
    int32_t index = 0;
    for (const auto view =
            scene->GetRegistry()->view<const SceneNodeComponent, const PointLightComponent>();
        const auto& [entity, node, light] : view.each())
    {
        if (!node.id) continue;
        if (node.id == light0->GetId()) index0 = index;
        if (node.id == light1->GetId()) index1 = index;
        ++index;
    }
    EXPECT_EQ(program->ints["_PointShadowIndices[0]"], index0);
    EXPECT_EQ(program->ints["_PointShadowIndices[1]"], index1);
}

TEST(SceneRendererShadowTest, PointOnlyShadowsDisableDirectionalShadowMap)
{
    auto scene = NewRef<Scene>("shadow");
    auto light = scene->EmplaceChild<PointLight>("point");

    SceneRenderingContext context{ .scene = scene.get() };
    context.shadowMaps.push_back({
        TextureKind::TextureCube,
        {},
        NewRef<FakeRenderTarget>(),
        light->GetId()});

    auto program = NewRef<ShadowTestProgram>();
    LightParamsTestPass lightParamsPass;
    lightParamsPass.SetShadowMapParams(*program, context);

    EXPECT_EQ(program->ints["_HasShadowMap"], 0);
    EXPECT_EQ(program->ints["_NumPointShadowMaps"], 1);
}

TEST(SceneRendererShadowTest, NonCastingReceiverContributesBoundsButIsNotDrawn)
{
    auto scene = NewRef<Scene>("shadow");
    auto light = scene->EmplaceChild<DirectionalLight>("light");
    light->Direction() = glm::vec3(0.0f, -1.0f, 0.0f);
    auto casterMaterial = NewRef<Material>("caster", 1);
    casterMaterial->castShadow = true;
    casterMaterial->receiveShadows = false;
    auto receiverMaterial = NewRef<Material>("receiver", 2);
    receiverMaterial->castShadow = false;
    receiverMaterial->receiveShadows = true;
    auto ignoredMaterial = NewRef<Material>("ignored", 3);
    ignoredMaterial->castShadow = false;
    ignoredMaterial->receiveShadows = false;
    auto caster = scene->EmplaceChild<SceneNode>("caster");
    caster->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(casterMaterial));
    auto receiver = scene->EmplaceChild<SceneNode>("receiver");
    receiver->SetPosition(glm::vec3(100.0f, 0.0f, 0.0f));
    receiver->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(receiverMaterial));
    auto ignored = scene->EmplaceChild<SceneNode>("ignored");
    ignored->SetPosition(glm::vec3(1000.0f, 0.0f, 0.0f));
    ignored->AddComponent<MeshComponent>()->SetMesh(MakeShadowTestMesh(ignoredMaterial));

    auto rendering = NewRef<ShadowTestRendering>();
    ShadowTestFactory factory;
    RenderSystem renderSystem(rendering, &factory);
    ShadowPass pass;
    ASSERT_TRUE(pass.Init(factory));
    SceneRenderingContext context{ .scene = scene.get() };
    pass.Begin(renderSystem, context);
    pass.Render(renderSystem, context);
    pass.End(renderSystem, context);

    EXPECT_EQ(rendering->draws, 1);
    ASSERT_EQ(context.shadowMaps.size(), 1u);
    const auto& lightSpaceMatrix = context.shadowMaps.front().lightSpaceMatrices.front();
    const auto receiverClip = lightSpaceMatrix * glm::vec4(100.0f, 0.0f, 0.0f, 1.0f);
    EXPECT_LE(std::abs(receiverClip.x / receiverClip.w), 1.0f);
    EXPECT_LE(std::abs(receiverClip.y / receiverClip.w), 1.0f);
    EXPECT_LE(std::abs(receiverClip.z / receiverClip.w), 1.0f);
    const auto ignoredClip = lightSpaceMatrix * glm::vec4(1000.0f, 0.0f, 0.0f, 1.0f);
    EXPECT_GT(std::abs(ignoredClip.x / ignoredClip.w), 1.0f);

    casterMaterial->castShadow = false;
    casterMaterial->receiveShadows = false;
    SceneRenderingContext noCastersContext{ .scene = scene.get() };
    pass.Begin(renderSystem, noCastersContext);
    pass.Render(renderSystem, noCastersContext);
    pass.End(renderSystem, noCastersContext);
    EXPECT_EQ(rendering->draws, 1);
    EXPECT_TRUE(noCastersContext.shadowMaps.empty());
    LightParamsTestPass lightParamsPass;
    lightParamsPass.SetDirectLightParams(*factory.program, *scene);
    lightParamsPass.SetShadowMapParams(*factory.program, noCastersContext);
    EXPECT_EQ(factory.program->ints["_ShadowLightIndex"], -1);
    EXPECT_EQ(factory.program->ints["_HasShadowMap"], 0);
}