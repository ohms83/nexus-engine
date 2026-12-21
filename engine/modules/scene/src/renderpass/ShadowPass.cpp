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

struct ShadowPass::ShadowBounds
{
    glm::vec3 center;
    float radius;
};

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
        // WorkerThread tasks currently run on the thread dispatching the phase.
        m_taskScheduler->ScheduleTask(NewRef<RepeatTask>(-1, [&] {
            if (const auto* scene = GetScene()) PrepareDirectLightData(*scene);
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
#if 0
    const auto& registry = *sceneCtx.scene->GetRegistry();

    Array<SceneNode*> lights;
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
        lights.push_back(lightNode);
    }

    if (!lights.size())
    {
        return;
    }

    Array<ShadowMesh> shadowMeshes;
    Array<ShadowBounds> receivers;
    Array<ShadowBounds> casters;
    glm::vec3 receiverBoundsMin(std::numeric_limits<float>::max());
    glm::vec3 receiverBoundsMax(std::numeric_limits<float>::lowest());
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
                shadowMeshes.push_back({mesh, modelMatrix});
                casters.push_back({center, radius});
            }
            if (material->receiveShadows &&
                (!mainView || viewFrustum.IsSphereInside(center, radius)))
            {
                receivers.push_back({center, radius});
                receiverBoundsMin = glm::min(receiverBoundsMin, center - radius);
                receiverBoundsMax = glm::max(receiverBoundsMax, center + radius);
            }
        }

        if (receivers.empty() || shadowMeshes.empty())
        {
            return;
        }
    }

    auto& shadowProgram = *m_directShadowProgram;
    shadowProgram.Bind();

    for (auto* light : lights)
    {
        ZoneScoped;
        const auto& lightName = light->GetName();
        ZoneName(lightName.c_str(), lightName.size());
        DirectionalLight* shadowLight = CAST<DirectionalLight*>(light);
        if (!shadowLight) continue;

        const glm::vec3 unnormalizedDirection =
            shadowLight->GetGlobalOrientation() * shadowLight->Direction();
        const float directionLength = glm::length(unnormalizedDirection);
        if (!std::isfinite(directionLength) || directionLength < 0.000001f)
        {
            LOG_WARNING(LogShadowPass, std::format("Light: {}. ", light->GetName()) +
                "Directional shadow map is disabled because the light direction is invalid.");
            continue;
        }
        const glm::vec3 lightDirection = unnormalizedDirection / directionLength;

        const glm::vec3 center = (receiverBoundsMin + receiverBoundsMax) * 0.5f;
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
            for (const auto& receiver : receivers)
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
        for (const auto& caster : casters)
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
        m_lightSpaceMatrix = lightProjection * lightView;

        auto& shadowMap = shadowLight->BindShadowMap(rs);
        shadowMap.lightSpaceMatrices.clear();
        shadowMap.lightSpaceMatrices.emplace_back(m_lightSpaceMatrix);
        shadowProgram.SetUniformMatrix("_LightSpaceMatrix", m_lightSpaceMatrix, false);
    
        const auto drawCommands = CreateShadowDrawCommands(shadowMeshes, false);
        RenderShadowDrawCommands(rs, shadowProgram, drawCommands);
        shadowLight->UnbindShadowMap(rs);

        sceneCtx.shadowMaps.emplace_back(shadowMap);
    }
#endif
    if (!sceneCtx.scene) return;

    auto& lightShadowList = m_lightShadowList[INT_CAST(LightType::Directional)];
    bool needsPreparation;
    {
        std::lock_guard lock(lightShadowList.mutex);
        needsPreparation = !lightShadowList.prepared || lightShadowList.scene != sceneCtx.scene;
    }
    if (needsPreparation) PrepareDirectLightData(*sceneCtx.scene);

    Array<LightShadowInfo> lightInfos;
    {
        std::lock_guard lock(lightShadowList.mutex);
        if (lightShadowList.scene != sceneCtx.scene || !lightShadowList.prepared) return;
        lightInfos = std::move(lightShadowList.infoList);
        lightShadowList.prepared = false;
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
    if (!m_pointShadowProgram) return;

    ZoneScopedN("ShadowPass_RenderPointLightShadowMap");
    const auto& scene = *sceneCtx.scene;
    const auto& registry = *scene.GetRegistry();
    const auto partition = scene.GetPartition();

    struct LightData
    {
        SceneNode* lightNode;
        glm::vec3 pos;
        float farPlane;
    };

    const auto mainView = ISceneView::GetMainView();
    if (!mainView) return;

    Array<LightData> lights;
    const auto frustum = mainView->GetViewFrustum();
    for (const auto view = registry.view<const SceneNodeComponent, const PointLightComponent>();
         const auto& [entity, nodeComponent, light] : view.each())
    {
        auto lightNode = SceneNode::FindNode(nodeComponent.id);
        if (!lightNode)
        {
            LOG_ERROR(LogShadowPass, std::format(
                "Point shadow map light node {} was not found.", nodeComponent.id.Value()));
            continue;
        }
        if (!lightNode->IsActive()) continue;
        if (!light.properties.canCastShadows) continue;

        const float configuredFarPlane = light.properties.cutoffRange;
        // Clamp far plane to the reasonable range
        const float farPlane = std::clamp(
            std::isfinite(configuredFarPlane) ? configuredFarPlane : 10000.0f,
            0.1f,
            10000.0f);
        LightData ld {lightNode, lightNode->GetGlobalPosition(), farPlane};
        // Cull the light by view frustum
        if (!frustum.IsSphereInside(ld.pos, ld.farPlane)) continue;
        lights.push_back(ld);
    }

    if (lights.empty()) return;

    auto shadowProgram = m_pointShadowProgram;
    shadowProgram->Bind();

    for (auto& ld : lights)
    {
        PointLight* shadowLight = CAST<PointLight*>(ld.lightNode);
        if (!shadowLight) continue;

        const PointLightComponent* lightComponent =
            shadowLight->GetComponent<PointLightComponent>();
        if (!lightComponent) continue;

        Array<SceneNode*> nodes;
        Sphere lightBound(ld.pos, ld.farPlane);
        if (partition)
        {
            ZoneScopedN("ShadowPass_QueryReciever");
            HashSet<SceneNode*> queryResults;
            SceneProfiler::BeginQuery(std::format("Shadow Mesh {}", shadowLight->GetName()));
            partition->Query(lightBound, queryResults);
            SceneProfiler::EndQuery();
            nodes.reserve(queryResults.size());
            for (const auto node : queryResults)
            {
                if (!node) continue;
                nodes.push_back(node);
            }
        }
        else
        {
            ZoneScopedN("ShadowPass_QueryReciever_NoPartition");
            // A scene partition not found. All meshes will be included.
            // WARNING: This will greatly impact the performance.
            SceneProfiler::BeginQuery(std::format("Shadow Mesh {}", shadowLight->GetName()));
            for (const auto view =
                    registry.view<const SceneNodeComponent, const MeshComponent>();
                const auto& [entity, nodeComponent, meshComponent] : view.each())
            {
                auto* node = SceneNode::FindNode(nodeComponent.id);
                if (node)
                {
                    auto meshBound = node->GetBoundingSphere();
                    if (Geom::IsIntersect(lightBound, meshBound)) {
                        nodes.push_back(node);
                        continue;
                    }
                    SceneProfiler::RecordNodeCulled(*node);
                }
            }
            SceneProfiler::EndQuery();
        }

        Array<ShadowMesh> shadowMeshes;
        {
            ZoneScopedN("ShadowPass_PrepareShadowMesh");
            shadowMeshes.reserve(nodes.size());
            for (auto* node : nodes)
            {
                if (!node || !node->IsActive()) continue;
                auto meshComponent = node->GetComponent<MeshComponent>();
                if (!meshComponent) continue;
                const auto mesh = meshComponent->GetMesh();
                if (!mesh) continue;
                const auto material = mesh->GetMaterial();
                if (!material || !material->castShadow) continue;

                shadowMeshes.push_back({
                    mesh,
                    Matrix::ExpandAffine(node->GetGlobalAffineTransform())});
            }
        }

        if (shadowMeshes.empty()) continue;

        {
            ZoneScopedN("ShadowPass_RenderShadowMesh");
            glm::mat4 shadowProj =
                glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, ld.farPlane);
            std::array<glm::mat4, 6> shadowTransforms;
            shadowTransforms[0] = shadowProj *
                glm::lookAt(ld.pos, ld.pos + glm::vec3( 1.0, 0.0, 0.0), glm::vec3(0.0,-1.0, 0.0));
            shadowTransforms[1] = shadowProj *
                glm::lookAt(ld.pos, ld.pos + glm::vec3(-1.0, 0.0, 0.0), glm::vec3(0.0,-1.0, 0.0));
            shadowTransforms[2] = shadowProj *
                glm::lookAt(ld.pos, ld.pos + glm::vec3( 0.0, 1.0, 0.0), glm::vec3(0.0, 0.0, 1.0));
            shadowTransforms[3] = shadowProj *
                glm::lookAt(ld.pos, ld.pos + glm::vec3( 0.0,-1.0, 0.0), glm::vec3(0.0, 0.0,-1.0));
            shadowTransforms[4] = shadowProj *
                glm::lookAt(ld.pos, ld.pos + glm::vec3( 0.0, 0.0, 1.0), glm::vec3(0.0,-1.0, 0.0));
            shadowTransforms[5] = shadowProj *
                glm::lookAt(ld.pos, ld.pos + glm::vec3( 0.0, 0.0,-1.0), glm::vec3(0.0,-1.0, 0.0));

            auto& shadowMap = shadowLight->BindShadowMap(rs);
            shadowMap.lightSpaceMatrices.clear();
            shadowMap.lightSpaceMatrices.reserve(6);
            for (int face = 0; face < 6; ++face)
            {
                shadowProgram->SetUniformMatrix(
                    std::format("_ShadowMatrices[{}]", face),
                    shadowTransforms[face],
                    false);
                shadowMap.lightSpaceMatrices.emplace_back(shadowTransforms[face]);
            }
            shadowProgram->SetUniformVector("_LightPos", ld.pos);
            shadowProgram->SetUniformFloat("_FarPlane", ld.farPlane);

            const auto drawCommands = CreateShadowDrawCommands(shadowMeshes, true);
            RenderShadowDrawCommands(rs, *shadowProgram, drawCommands);

            shadowLight->UnbindShadowMap(rs);
            sceneCtx.shadowMaps.emplace_back(shadowMap);
        }
    }

    shadowProgram->Unbind();
}

void ShadowPass::PrepareDirectLightData(const Scene& scene)
{
    constexpr int32_t index = INT_CAST(LightType::Directional);
    auto& lightShadowList = m_lightShadowList[index];
    const auto& registry = *scene.GetRegistry();

    Array<Identifier> lights;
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
        lights.push_back(lightNode->GetId());
    }

    Array<LightShadowInfo> lightInfos;
    Array<ShadowMesh> shadowMeshes;
    Array<ShadowBounds> receivers;
    Array<ShadowBounds> casters;
    glm::vec3 receiverBoundsMin(std::numeric_limits<float>::max());
    glm::vec3 receiverBoundsMax(std::numeric_limits<float>::lowest());
    const auto mainView = ISceneView::GetMainView();
    const auto viewFrustum = mainView ? mainView->GetViewFrustum() : Frustum {};

    if (!lights.empty())
    {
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
                    shadowMeshes.push_back({mesh, modelMatrix});
                    casters.push_back({center, radius});
                }
                if (material->receiveShadows &&
                    (!mainView || viewFrustum.IsSphereInside(center, radius)))
                {
                    receivers.push_back({center, radius});
                    receiverBoundsMin = glm::min(receiverBoundsMin, center - radius);
                    receiverBoundsMax = glm::max(receiverBoundsMax, center + radius);
                }
            }
        }

        if (!receivers.empty() && !shadowMeshes.empty())
        {
            for (const auto lightId : lights)
            {
                LightShadowInfo info{.lightId = lightId};
                if (!ComputeLightSpaceMatrix(info, receiverBoundsMin, receiverBoundsMax, receivers, casters))
                    continue;
                info.shadowMeshes = shadowMeshes;
                lightInfos.push_back(std::move(info));
            }
        }
    }

    std::lock_guard lock(lightShadowList.mutex);
    lightShadowList.infoList = std::move(lightInfos);
    lightShadowList.scene = &scene;
    lightShadowList.prepared = true;
}

bool ShadowPass::ComputeLightSpaceMatrix(
    LightShadowInfo& lightInfo,
    const glm::vec3& receiverBoundsMin,
    const glm::vec3& receiverBoundsMax,
    const Array<ShadowBounds>& receivers,
    const Array<ShadowBounds>& casters)
{
    ZoneScoped;
    const auto light = SceneNode::FindNode(lightInfo.lightId);
    if (!light) return false;

    const auto& lightName = light->GetName();
    ZoneName(lightName.c_str(), lightName.size());
    DirectionalLight* shadowLight = D_CAST<DirectionalLight*>(light);
    if (!shadowLight) return false;

    const glm::vec3 unnormalizedDirection =
        shadowLight->GetGlobalOrientation() * shadowLight->Direction();
    const float directionLength = glm::length(unnormalizedDirection);
    if (!std::isfinite(directionLength) || directionLength < 0.000001f)
    {
        LOG_WARNING(LogShadowPass, std::format("Light: {}. ", light->GetName()) +
            "Directional shadow map is disabled because the light direction is invalid.");
        return false;
    }
    const glm::vec3 lightDirection = unnormalizedDirection / directionLength;

    const glm::vec3 center = (receiverBoundsMin + receiverBoundsMax) * 0.5f;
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
        for (const auto& receiver : receivers)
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
    for (const auto& caster : casters)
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
    return true;
}
