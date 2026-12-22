#include "nexus/scene/renderpass/ShadowPass.h"
#include "nexus/scene/component/SceneNodeComponent.h"
#include "nexus/scene/component/MeshComponent.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/Light.h"
#include "nexus/scene/SceneProfiler.h"

#include "nexus/math/Matrix.h"
#include "nexus/graphics/RenderSystem.h"
#include "nexus/task/TaskScheduler.h"
#include "nexus/task/RepeatTask.h"

USING_NAMESPACE_NXS;

DEFINE_LOG(ShadowPass);

#define LIGHT_SHADOW 1

namespace
{
    struct ShadowDrawCommand
    {
        // layout: [translucent:1][diffuse:1][opacity:1][materialId:29]
        uint32_t key = 0;
        Ref<VertexBuffer> vertexBuffer = nullptr;
        Ref<IndexBuffer> indexBuffer = nullptr;
        Texture* diffuseMap = nullptr;
        Texture* opacityMap = nullptr;
        glm::mat4 modelMatrix {};

        void ComputeKey(const Material* material)
        {
            uint32_t blend = (material->blendMode != BlendMode::None ? 1u : 0u) << 31;
            key = blend
                    | (diffuseMap ? 1u : 0u) << 30
                    | (opacityMap ? 1u : 0u) << 29
                    | std::clamp(material->GetId(), 0u, 0x1FFFFFFFu);
        }
    };

    Array<ShadowDrawCommand> CreateShadowDrawCommands(
        const Array<ShadowMesh>& shadowMeshes, bool alphaTestOpaque)
    {
        ZoneScopedN("ShadowPass_CreateDrawCommands");
        Array<ShadowDrawCommand> commands;
        commands.reserve(shadowMeshes.size());
        for (const auto& shadowMesh : shadowMeshes)
        {
            const auto& mesh = shadowMesh.mesh;
            const auto vertexBuffer = mesh->GetVertexBuffer();
            const auto indexBuffer = mesh->GetIndexBuffer();
            const auto material = mesh->GetMaterial().get();
            if (!vertexBuffer || !indexBuffer) continue;

            auto& command = commands.emplace_back(ShadowDrawCommand {
                .vertexBuffer = vertexBuffer,
                .indexBuffer = indexBuffer,
                .modelMatrix = shadowMesh.modelMatrix
            });
            if (alphaTestOpaque || material->blendMode != BlendMode::None)
            {
                for (const auto& texture : material->GetAllTextures())
                {
                    if (texture.type == TextureType::Diffuse)
                    {
                        command.diffuseMap = texture.texture.get();
                    }
                    else if (texture.type == TextureType::Opacity)
                    {
                        command.opacityMap = texture.texture.get();
                    }
                }
            }
            command.ComputeKey(material);
        }
        {
            ZoneScopedN("ShadowPass_SortDrawCommands");
            std::ranges::sort(commands, std::ranges::less{}, &ShadowDrawCommand::key);
        }
        return commands;
    }

    void RenderShadowDrawCommands(
        RenderSystem& rs, GpuProgram& shadowProgram, const Array<ShadowDrawCommand>& commands)
    {
        ZoneScopedN("ShadowPass_RenderShadowMap");
        bool hasDiffuseMap = false;
        bool hasOpacityMap = false;
        Texture* diffuseMap = nullptr;
        Texture* opacityMap = nullptr;

        shadowProgram.SetUniformInt("_HasDiffuseMap", 0);
        shadowProgram.SetUniformInt("_HasOpacityMap", 0);
        rs.GetRenderInterface()->ClearDepth(1.0);
        for (const auto& command : commands)
        {
            const bool commandHasDiffuseMap = command.diffuseMap != nullptr;
            const bool commandHasOpacityMap = command.opacityMap != nullptr;
            if (hasDiffuseMap != commandHasDiffuseMap)
            {
                hasDiffuseMap = commandHasDiffuseMap;
                shadowProgram.SetUniformInt("_HasDiffuseMap", hasDiffuseMap ? 1 : 0);
            }
            if (hasOpacityMap != commandHasOpacityMap)
            {
                hasOpacityMap = commandHasOpacityMap;
                shadowProgram.SetUniformInt("_HasOpacityMap", hasOpacityMap ? 1 : 0);
            }
            if (command.diffuseMap && diffuseMap != command.diffuseMap)
            {
                shadowProgram.SetUniformTexture2D("_DiffuseMap", command.diffuseMap->GetProxy(), 0);
                diffuseMap = command.diffuseMap;
            }
            if (command.opacityMap && opacityMap != command.opacityMap)
            {
                shadowProgram.SetUniformTexture2D("_OpacityMap", command.opacityMap->GetProxy(), 1);
                opacityMap = command.opacityMap;
            }

            shadowProgram.SetUniformMatrix("_Model", command.modelMatrix, false);
            command.vertexBuffer->Bind();
            rs.DrawIndexed(command.indexBuffer);
        }
    }
}

ShadowPass::ShadowPass()
{
    name = "Shadow Pass";
    targetType = RenderTargetType::Offscreen;
    offscreenTarget = AttachmentDesc {
        .name = AttachmentDesc::shadowMap,
        .textureDesc = TextureDescription::DepthTextureDesc(2048, 2048),
    };

    commandSortType = CommandSortType::FrontToBack;
    pipelineState.depthTest = true;
    pipelineState.depthWrite = true;
    pipelineState.depthFunction = DepthFunction::Lesser;
    pipelineState.overrideBlendMode = BlendMode::None;
    pipelineState.cullMode = PolygonFacing::Back;
}

bool ShadowPass::Init(const IGpuResourceFactory& factory)
{
    if (!RenderPass::Init(factory))
    {
        enabled = false;
        return false;
    }
    if (!offscreenTarget.IsValid() || offscreenTarget.name != AttachmentDesc::shadowMap)
    {
        LOG_ERROR(LogShadowPass, "Failed to create a directional shadow map render target.");
        enabled = false;
        return false;
    }

    bool ok = CreatePointShadowShader(factory);
    ok &= CreateDirectShadowShader(factory);
    if (ok)
    {
        m_taskScheduler = NewRef<TaskScheduler>();
        m_taskScheduler->ScheduleTask(NewRef<RepeatTask>(-1, [this] {
            // Release old GPU resources on the rendering thread before replacing the snapshot.
            {
                std::lock_guard lock(m_directShadowList.mutex);
                m_directShadowList.infoList.clear();
                m_directShadowList.prepared = false;
            }
            {
                std::lock_guard lock(m_pointShadowList.mutex);
                m_pointShadowList.infoList.clear();
                m_pointShadowList.prepared = false;
            }
            const auto* scene = GetScene();
            return true;
        }), TaskScheduler::UpdatePhase::PostUpdate, TaskScheduler::TaskQueue::MainThread);
        m_taskScheduler->ScheduleTask(NewRef<RepeatTask>(-1, [this] {
            const auto* scene = GetScene();
            m_directShadowInput = scene ? GatherDirectLightData(*scene) : DirectShadowInput{};
            ProcessDirectLightData(m_directShadowInput);
            return true;
        }), TaskScheduler::UpdatePhase::PostUpdate, TaskScheduler::TaskQueue::WorkerThread);
        m_taskScheduler->ScheduleTask(NewRef<RepeatTask>(-1, [this] {
            {
                std::lock_guard lock(m_pointShadowList.mutex);
                m_pointShadowList.infoList.clear();
                m_pointShadowList.prepared = false;
            }
            const auto* scene = GetScene();
            m_pointShadowInput = scene ? GatherPointLightData(*scene) : PointShadowInput{};
            ProcessPointLightData(m_pointShadowInput);
            return true;
        }), TaskScheduler::UpdatePhase::PostUpdate, TaskScheduler::TaskQueue::WorkerThread);
    }
    else
    {
        enabled = false;
    }
    return ok;
}

bool ShadowPass::CreateDirectShadowShader(const IGpuResourceFactory& factory)
{
    m_directShadowProgram = factory.CreateGpuProgram();
    constexpr auto vertexSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 6) in vec2 aTexCoord0;
        uniform mat4 _Model;
        uniform mat4 _LightSpaceMatrix;
        out vec2 TexCoord0;
        void main()
        {
            TexCoord0 = aTexCoord0;
            gl_Position = _LightSpaceMatrix * _Model * vec4(aPos, 1.0);
        }
    )";
    constexpr auto fragmentSource = R"(
        #version 330 core
        in vec2 TexCoord0;
        uniform sampler2D _DiffuseMap;
        uniform sampler2D _OpacityMap;
        uniform int _HasDiffuseMap;
        uniform int _HasOpacityMap;
        void main()
        {
            float alpha = 1.0;
            if (_HasDiffuseMap != 0)
            {
                alpha *= texture(_DiffuseMap, TexCoord0).a;
            }
            if (_HasOpacityMap != 0)
            {
                alpha *= texture(_OpacityMap, TexCoord0).r;
            }
            if (alpha < 0.5)
            {
                discard;
            }
        }
    )";
    m_directShadowProgram->BeginCompile()
        .AddSource(vertexSource, GpuProgram::Type::Vertex)
        .AddSource(fragmentSource, GpuProgram::Type::Fragment)
        .Compile();

    if (m_directShadowProgram->GetHandle() == 0)
    {
        LOG_ERROR(LogShadowPass, "Failed to compile the directional shadow map shader.");
        enabled = false;
        return false;
    }
    return true;
}

bool ShadowPass::CreatePointShadowShader(const IGpuResourceFactory& factory)
{
    m_pointShadowProgram = factory.CreateGpuProgram();
    constexpr auto vertexSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 6) in vec2 aTexCoord0;
        uniform mat4 _Model;
        out vec2 TexCoord0;
        void main()
        {
            TexCoord0 = aTexCoord0;
            gl_Position = _Model * vec4(aPos, 1.0);
        }
    )";
    constexpr auto geometrySource = R"(
        #version 330 core
        layout (triangles) in;
        layout (triangle_strip, max_vertices=18) out;

        uniform mat4 _ShadowMatrices[6];

        out vec4 FragPos; // FragPos from GS (output per emitvertex)
        in vec2 TexCoord0[];
        out vec2 ShadowTexCoord0;

        void main()
        {
            for(int face = 0; face < 6; ++face)
            {
                gl_Layer = face; // built-in variable that specifies to which face we render.
                for(int i = 0; i < 3; ++i) // for each triangle vertex
                {
                    FragPos = gl_in[i].gl_Position;
                    ShadowTexCoord0 = TexCoord0[i];
                    gl_Position = _ShadowMatrices[face] * FragPos;
                    EmitVertex();
                }    
                EndPrimitive();
            }
        }
    )";
    constexpr auto fragmentSource = R"(
        #version 330 core
        in vec4 FragPos;
        in vec2 ShadowTexCoord0;

        uniform vec3 _LightPos;
        uniform float _FarPlane;
        uniform sampler2D _DiffuseMap;
        uniform sampler2D _OpacityMap;
        uniform int _HasDiffuseMap;
        uniform int _HasOpacityMap;

        void main()
        {
            float alpha = 1.0;
            if (_HasDiffuseMap != 0)
            {
                alpha *= texture(_DiffuseMap, ShadowTexCoord0).a;
            }
            if (_HasOpacityMap != 0)
            {
                alpha *= texture(_OpacityMap, ShadowTexCoord0).r;
            }
            if (alpha < 0.5)
            {
                discard;
            }

            // get distance between fragment and light source
            float lightDistance = length(FragPos.xyz - _LightPos);
            
            // map to [0;1] range by dividing by far_plane
            lightDistance = lightDistance / _FarPlane;
            
            // write this as modified depth
            gl_FragDepth = lightDistance;
        }  
    )";

    m_pointShadowProgram->BeginCompile()
        .AddSource(vertexSource, GpuProgram::Type::Vertex)
        .AddSource(fragmentSource, GpuProgram::Type::Fragment)
        .AddSource(geometrySource, GpuProgram::Type::Geometry)
        .Compile();
    if (m_pointShadowProgram->GetHandle() == 0)
    {
        LOG_ERROR(LogShadowPass, "Failed to compile the point shadow map shader.");
        enabled = false;
        return false;
    }
    return true;
}

void ShadowPass::Render(RenderSystem& rs, SceneRenderingContext& sceneCtx)
{
    RenderDirectLight(rs, sceneCtx);
    RenderPointLight(rs, sceneCtx);
}

void ShadowPass::Begin_Internal(RenderSystem& rs, SceneRenderingContext& sceneCtx)
{
    if (offscreenTarget.renderTarget)
    {
        offscreenTarget.renderTarget->Bind(rs);
    }
}

void ShadowPass::End_Internal(RenderSystem& rs, SceneRenderingContext& sceneCtx)
{
    if (offscreenTarget.renderTarget)
    {
        offscreenTarget.renderTarget->Unbind(rs);
    }
}

void ShadowPass::RenderDirectLight(RenderSystem& rs, SceneRenderingContext& sceneCtx)
{
    if (!m_directShadowProgram) return;

    ZoneScopedN("ShadowPass_RenderDirectionalShadowMap");
    if (!sceneCtx.scene) return;

    bool needsPreparation;
    {
        std::lock_guard lock(m_directShadowList.mutex);
        needsPreparation = !m_directShadowList.prepared || m_directShadowList.scene != sceneCtx.scene;
    }
    if (needsPreparation) ProcessDirectLightData(GatherDirectLightData(*sceneCtx.scene));

    Array<LightShadowInfo> lightInfos;
    {
        std::lock_guard lock(m_directShadowList.mutex);
        if (m_directShadowList.scene != sceneCtx.scene || !m_directShadowList.prepared) return;
        lightInfos = std::move(m_directShadowList.infoList);
        m_directShadowList.prepared = false;
    }

    auto& shadowProgram = *m_directShadowProgram;
    shadowProgram.Bind();

    for (const auto& info : lightInfos)
    {
        DirectionalLight* shadowLight = D_CAST<DirectionalLight*>(SceneNode::FindNode(info.lightId));
        if (!shadowLight) continue;

        auto& shadowMap = shadowLight->BindShadowMap(rs);
        shadowMap.lightSpaceMatrices.clear();
        shadowMap.lightSpaceMatrices.emplace_back(info.lightSpaceMatrix);
        shadowProgram.SetUniformMatrix("_LightSpaceMatrix", info.lightSpaceMatrix, false);

        const auto drawCommands = CreateShadowDrawCommands(info.shadowMeshes, false);
        RenderShadowDrawCommands(rs, shadowProgram, drawCommands);
        shadowLight->UnbindShadowMap(rs);

        sceneCtx.shadowMaps.emplace_back(shadowMap);
    }

    shadowProgram.Unbind();
}

void ShadowPass::RenderPointLight(RenderSystem& rs, SceneRenderingContext& sceneCtx)
{
    if (!m_pointShadowProgram || !sceneCtx.scene) return;

    ZoneScopedN("ShadowPass_RenderPointLightShadowMap");
    bool needsPreparation;
    {
        std::lock_guard lock(m_pointShadowList.mutex);
        needsPreparation = !m_pointShadowList.prepared || m_pointShadowList.scene != sceneCtx.scene;
    }
    if (needsPreparation) ProcessPointLightData(GatherPointLightData(*sceneCtx.scene));

    Array<PointShadowInfo> lightInfos;
    {
        std::lock_guard lock(m_pointShadowList.mutex);
        if (!m_pointShadowList.prepared || m_pointShadowList.scene != sceneCtx.scene) return;
        lightInfos = std::move(m_pointShadowList.infoList);
        m_pointShadowList.prepared = false;
    }
    if (lightInfos.empty()) return;

    auto& shadowProgram = *m_pointShadowProgram;
    shadowProgram.Bind();
    for (const auto& info : lightInfos)
    {
        auto* shadowLight = D_CAST<PointLight*>(SceneNode::FindNode(info.lightId));
        if (!shadowLight) continue;
        auto& shadowMap = shadowLight->BindShadowMap(rs);
        shadowMap.lightSpaceMatrices.clear();
        shadowMap.lightSpaceMatrices.reserve(6);
        for (size_t face = 0; face < info.lightSpaceMatrices.size(); ++face)
        {
            shadowProgram.SetUniformMatrix(
                std::format("_ShadowMatrices[{}]", face), info.lightSpaceMatrices[face], false);
            shadowMap.lightSpaceMatrices.emplace_back(info.lightSpaceMatrices[face]);
        }
        shadowProgram.SetUniformVector("_LightPos", info.position);
        shadowProgram.SetUniformFloat("_FarPlane", info.farPlane);
        const auto drawCommands = CreateShadowDrawCommands(info.shadowMeshes, true);
        RenderShadowDrawCommands(rs, shadowProgram, drawCommands);
        shadowLight->UnbindShadowMap(rs);
        sceneCtx.shadowMaps.emplace_back(shadowMap);
    }
    shadowProgram.Unbind();
}

ShadowPass::PointShadowInput ShadowPass::GatherPointLightData(const Scene& scene)
{
    PointShadowInput input;
    input.scene = &scene;
    const auto* mainView = ISceneView::GetMainView();
    if (!mainView) return input;

    const auto& registry = *scene.GetRegistry();
    const auto partition = scene.GetPartition();
    const auto frustum = mainView->GetViewFrustum();
    for (const auto view = registry.view<const SceneNodeComponent, const PointLightComponent>();
         const auto& [entity, nodeComponent, light] : view.each())
    {
        auto* lightNode = SceneNode::FindNode(nodeComponent.id);
        if (!lightNode)
        {
            LOG_ERROR(LogShadowPass, std::format(
                "Point shadow map light node {} was not found.", nodeComponent.id.Value()));
            continue;
        }
        if (!lightNode->IsActive() || !light.properties.canCastShadows ||
            !D_CAST<PointLight*>(lightNode)) continue;

        const float configuredFarPlane = light.properties.cutoffRange;
        const float farPlane = std::clamp(
            std::isfinite(configuredFarPlane) ? configuredFarPlane : 10000.0f, 0.1f, 10000.0f);
        const auto position = lightNode->GetGlobalPosition();
        if (!frustum.IsSphereInside(position, farPlane)) continue;

        PointLightInput lightInput{
            .lightId = nodeComponent.id,
            .position = position,
            .farPlane = farPlane,
            .cullCandidates = !partition
        };
        const Sphere lightBound(position, farPlane);
        Array<SceneNode*> nodes;
        SceneProfiler::BeginQuery(std::format("Shadow Mesh {}", lightNode->GetName()));
        if (partition)
        {
            ZoneScopedN("ShadowPass_QueryReceiver");
            HashSet<SceneNode*> results;
            partition->Query(lightBound, results);
            nodes.reserve(results.size());
            for (auto* node : results)
                if (node) nodes.push_back(node);
        }
        else
        {
            ZoneScopedN("ShadowPass_QueryReceiver_NoPartition");
            for (const auto meshView = registry.view<const SceneNodeComponent, const MeshComponent>();
                 const auto& [meshEntity, meshNode, meshComponent] : meshView.each())
            {
                auto* node = SceneNode::FindNode(meshNode.id);
                if (!node) continue;
                if (SceneProfiler::IsProfiling() &&
                    !Geom::IsIntersect(lightBound, node->GetBoundingSphere()))
                    SceneProfiler::RecordNodeCulled(*node);
                nodes.push_back(node);
            }
        }
        SceneProfiler::EndQuery();

        lightInput.candidates.reserve(nodes.size());
        for (auto* node : nodes)
        {
            if (!node->IsActive()) continue;
            const auto* meshComponent = node->GetComponent<MeshComponent>();
            if (!meshComponent) continue;
            const auto mesh = meshComponent->GetMesh();
            if (!mesh) continue;
            const auto material = mesh->GetMaterial();
            if (!material || !material->castShadow) continue;

            lightInput.candidates.push_back({
                .shadowMesh = {mesh, Matrix::ExpandAffine(node->GetGlobalAffineTransform())},
                .bound = lightInput.cullCandidates ? node->GetBoundingSphere() : Sphere{}
            });
        }
        input.lights.push_back(std::move(lightInput));
    }
    return input;
}

void ShadowPass::ProcessPointLightData(const PointShadowInput& input)
{
    ZoneScopedN("ShadowPass_PreparePointLight");
    Array<PointShadowInfo> lightInfos;
    for (const auto& light : input.lights)
    {
        PointShadowInfo info{
            .lightId = light.lightId,
            .position = light.position,
            .farPlane = light.farPlane
        };
        const Sphere lightBound(light.position, light.farPlane);
        info.shadowMeshes.reserve(light.candidates.size());
        for (const auto& candidate : light.candidates)
        {
            if (!light.cullCandidates || Geom::IsIntersect(lightBound, candidate.bound))
                info.shadowMeshes.push_back(candidate.shadowMesh);
        }
        if (info.shadowMeshes.empty()) continue;

        const auto projection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, light.farPlane);
        const auto& pos = light.position;
        info.lightSpaceMatrices[0] = projection *
            glm::lookAt(pos, pos + glm::vec3( 1.0, 0.0, 0.0), glm::vec3(0.0,-1.0, 0.0));
        info.lightSpaceMatrices[1] = projection *
            glm::lookAt(pos, pos + glm::vec3(-1.0, 0.0, 0.0), glm::vec3(0.0,-1.0, 0.0));
        info.lightSpaceMatrices[2] = projection *
            glm::lookAt(pos, pos + glm::vec3( 0.0, 1.0, 0.0), glm::vec3(0.0, 0.0, 1.0));
        info.lightSpaceMatrices[3] = projection *
            glm::lookAt(pos, pos + glm::vec3( 0.0,-1.0, 0.0), glm::vec3(0.0, 0.0,-1.0));
        info.lightSpaceMatrices[4] = projection *
            glm::lookAt(pos, pos + glm::vec3( 0.0, 0.0, 1.0), glm::vec3(0.0,-1.0, 0.0));
        info.lightSpaceMatrices[5] = projection *
            glm::lookAt(pos, pos + glm::vec3( 0.0, 0.0,-1.0), glm::vec3(0.0,-1.0, 0.0));
        lightInfos.push_back(std::move(info));
    }

    std::lock_guard lock(m_pointShadowList.mutex);
    m_pointShadowList.infoList = std::move(lightInfos);
    m_pointShadowList.scene = input.scene;
    m_pointShadowList.prepared = true;
}

ShadowPass::DirectShadowInput ShadowPass::GatherDirectLightData(const Scene& scene)
{
    DirectShadowInput input;
    input.scene = &scene;
    input.receiverBoundsMin = glm::vec3(std::numeric_limits<float>::max());
    input.receiverBoundsMax = glm::vec3(std::numeric_limits<float>::lowest());
    const auto& registry = *scene.GetRegistry();

    for (const auto view = registry.view<const SceneNodeComponent, const DirectLightComponent>();
         const auto& [entity, nodeComponent, light] : view.each())
    {
        auto lightNode = SceneNode::FindNode(nodeComponent.id);
        if (!lightNode)
        {
            LOG_ERROR(LogShadowPass, std::format(
                "Directional shadow map light node {} was not found.", nodeComponent.id.Value()));
            continue;
        }
        if (!lightNode->IsActive()) continue;
        if (!light.properties.canCastShadows) continue;
        const auto* shadowLight = D_CAST<DirectionalLight*>(lightNode);
        if (!shadowLight) continue;
        const glm::vec3 direction = shadowLight->GetGlobalOrientation() * shadowLight->Direction();
        const float length = glm::length(direction);
        if (!std::isfinite(length) || length < 0.000001f)
        {
            LOG_WARNING(LogShadowPass, std::format("Light: {}. ", lightNode->GetName()) +
                "Directional shadow map is disabled because the light direction is invalid.");
            continue;
        }
        input.lights.push_back({lightNode->GetId(), direction / length, lightNode->GetName()});
    }

    if (input.lights.empty()) return input;

    const auto mainView = ISceneView::GetMainView();
    const auto viewFrustum = mainView ? mainView->GetViewFrustum() : Frustum {};
    {
        ZoneScopedN("ShadowPass_PopulateReceivers");
        for (const auto view = registry.view<const SceneNodeComponent, const MeshComponent>();
            const auto& [entity, nodeComponent, meshComponent] : view.each())
        {
            auto* node = SceneNode::FindNode(nodeComponent.id);
            const auto mesh = meshComponent.GetMesh();
            if (!node || !mesh || !node->IsActive()) continue;

            const auto material = mesh->GetMaterial();
            if (!material || (!material->castShadow && !material->receiveShadows)) continue;

            const glm::mat4 modelMatrix = Matrix::ExpandAffine(node->GetGlobalAffineTransform());
            const glm::vec3 center = glm::vec3(modelMatrix * glm::vec4(mesh->GetSphere().center, 1.0f));
            const float maxScale = std::max({
                glm::length(glm::vec3(modelMatrix[0])),
                glm::length(glm::vec3(modelMatrix[1])),
                glm::length(glm::vec3(modelMatrix[2]))});
            const float radius = std::max(mesh->GetSphere().radius * maxScale, 0.0f);
            if (material->castShadow)
            {
                input.shadowMeshes.push_back({mesh, modelMatrix});
                input.casters.push_back({center, radius});
            }
            if (material->receiveShadows &&
                (!mainView || viewFrustum.IsSphereInside(center, radius)))
            {
                input.receivers.push_back({center, radius});
                input.receiverBoundsMin = glm::min(input.receiverBoundsMin, center - radius);
                input.receiverBoundsMax = glm::max(input.receiverBoundsMax, center + radius);
            }
        }
    }
    return input;
}

void ShadowPass::ProcessDirectLightData(const DirectShadowInput& input)
{
    Array<LightShadowInfo> lightInfos;
    if (!input.receivers.empty() && !input.shadowMeshes.empty())
    {
        for (const auto& light : input.lights)
        {
            LightShadowInfo info{.lightId = light.lightId};
            ComputeLightSpaceMatrix(info, light, input);
            info.shadowMeshes = input.shadowMeshes;
            lightInfos.push_back(std::move(info));
        }
    }

    std::lock_guard lock(m_directShadowList.mutex);
    m_directShadowList.infoList = std::move(lightInfos);
    m_directShadowList.scene = input.scene;
    m_directShadowList.prepared = true;
}

void ShadowPass::ComputeLightSpaceMatrix(
    LightShadowInfo& lightInfo,
    const DirectionalLightInput& light,
    const DirectShadowInput& shadow)
{
    ZoneScoped;
    const auto& lightName = light.name;
    ZoneName(lightName.c_str(), lightName.size());
    const glm::vec3 lightDirection = light.direction;

    const glm::vec3 center = (shadow.receiverBoundsMin + shadow.receiverBoundsMax) * 0.5f;
    const glm::vec3 up = std::abs(glm::dot(lightDirection, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.98f
        ? glm::vec3(0.0f, 0.0f, 1.0f)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat4 initialLightView = glm::lookAt(
        center - lightDirection,
        center,
        up);

    glm::vec3 lightBoundsMin(std::numeric_limits<float>::max());
    glm::vec3 lightBoundsMax(std::numeric_limits<float>::lowest());
    {
        ZoneScopedN("ShadowPass_CalculateLightBounds");
        for (const auto& receiver : shadow.receivers)
        {
            const glm::vec3 lightCenter =
                glm::vec3(initialLightView * glm::vec4(receiver.center, 1.0f));
            const glm::vec3 extent(receiver.radius);
            lightBoundsMin = glm::min(lightBoundsMin, lightCenter - extent);
            lightBoundsMax = glm::max(lightBoundsMax, lightCenter + extent);
        }
    }

    Array<ShadowBounds> relevantCasters;
    float maxLightSpaceZ = lightBoundsMax.z;
    for (const auto& caster : shadow.casters)
    {
        const glm::vec3 lightCenter =
            glm::vec3(initialLightView * glm::vec4(caster.center, 1.0f));
        const float radius = caster.radius;
        if (lightCenter.x + radius < lightBoundsMin.x ||
            lightCenter.x - radius > lightBoundsMax.x ||
            lightCenter.y + radius < lightBoundsMin.y ||
            lightCenter.y - radius > lightBoundsMax.y ||
            lightCenter.z + radius < lightBoundsMin.z)
        {
            continue;
        }

        relevantCasters.push_back(caster);
        maxLightSpaceZ = std::max(maxLightSpaceZ, lightCenter.z + radius);
    }

    const float lightDistance = std::max(1.0f, maxLightSpaceZ + 1.1f);
    const glm::mat4 lightView = glm::lookAt(
        center - lightDirection * lightDistance,
        center,
        up);

    const float minExtent = 1.0f;
    if (lightBoundsMax.x - lightBoundsMin.x < minExtent)
    {
        const float xCenter = (lightBoundsMin.x + lightBoundsMax.x) * 0.5f;
        lightBoundsMin.x = xCenter - minExtent * 0.5f;
        lightBoundsMax.x = xCenter + minExtent * 0.5f;
    }
    if (lightBoundsMax.y - lightBoundsMin.y < minExtent)
    {
        const float yCenter = (lightBoundsMin.y + lightBoundsMax.y) * 0.5f;
        lightBoundsMin.y = yCenter - minExtent * 0.5f;
        lightBoundsMax.y = yCenter + minExtent * 0.5f;
    }

    const float xyPadding = std::max(
        std::max(lightBoundsMax.x - lightBoundsMin.x, lightBoundsMax.y - lightBoundsMin.y) * 0.01f,
        0.05f);
    lightBoundsMin.x -= xyPadding;
    lightBoundsMax.x += xyPadding;
    lightBoundsMin.y -= xyPadding;
    lightBoundsMax.y += xyPadding;

    float minLightSpaceZ = lightBoundsMin.z - (lightDistance - 1.0f);
    float maxFinalLightSpaceZ = lightBoundsMax.z - (lightDistance - 1.0f);
    for (const auto& caster : relevantCasters)
    {
        const glm::vec3 lightCenter =
            glm::vec3(lightView * glm::vec4(caster.center, 1.0f));
        minLightSpaceZ = std::min(minLightSpaceZ, lightCenter.z - caster.radius);
        maxFinalLightSpaceZ = std::max(maxFinalLightSpaceZ, lightCenter.z + caster.radius);
    }

    const float zPadding = std::max((maxFinalLightSpaceZ - minLightSpaceZ) * 0.01f, 0.1f);
    const float nearPlane = std::max(0.01f, -maxFinalLightSpaceZ - zPadding);
    const float farPlane = std::max(nearPlane + 0.1f, -minLightSpaceZ + zPadding);
    const glm::mat4 lightProjection = glm::ortho(
        lightBoundsMin.x,
        lightBoundsMax.x,
        lightBoundsMin.y,
        lightBoundsMax.y,
        nearPlane,
        farPlane);
    lightInfo.lightSpaceMatrix = lightProjection * lightView;
}
