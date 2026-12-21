#pragma once

#include "nexus/scene/renderpass/RenderPass.h"
#include "nexus/scene/component/LightComponent.h"

NXS_NAMESPACE
{
    class TaskScheduler;

    class ShadowPass : public RenderPass
    {
    public:
        ShadowPass();
        virtual ~ShadowPass() = default;

        bool Init(const IGpuResourceFactory& factory) override;
        void Render(RenderSystem& rs, SceneRenderingContext& sceneCtx) override;

    private:
        struct LightShadowInfo
        {
            Identifier lightId{};
            glm::mat4 lightSpaceMatrix{};
            Array<ShadowMesh> shadowMeshes;
        };

        struct LightShadowList
        {
            std::mutex mutex;
            Array<LightShadowInfo> infoList;
            const Scene* scene = nullptr;
            bool prepared = false;
        };

        struct ShadowBounds;

        void Begin_Internal(RenderSystem& rs, SceneRenderingContext& sceneCtx) override;
        void End_Internal(RenderSystem& rs, SceneRenderingContext& sceneCtx) override;

        bool CreateDirectShadowShader(const IGpuResourceFactory& factory);
        bool CreatePointShadowShader(const IGpuResourceFactory& factory);

        /**
         * Renders shadows for direct lights.
         */
        void RenderDirectLight(RenderSystem& rs, SceneRenderingContext& sceneCtx);
        /**
         * Renders shadows for point lights.
         */
        void RenderPointLight(RenderSystem& rs, SceneRenderingContext& sceneCtx);

        // Gather all the necessary information for the directional shadow rendering.
        void PrepareDirectLightData(const Scene& scene);
        bool ComputeLightSpaceMatrix(
            LightShadowInfo& lightInfo,
            const glm::vec3& receiverBoundsMin,
            const glm::vec3& receiverBoundsMax,
            const Array<ShadowBounds>& receivers,
            const Array<ShadowBounds>& casters);

        glm::mat4 m_lightSpaceMatrix{1.0f};
        bool m_shadowMapRendered = false;
        Ref<GpuProgram> m_directShadowProgram;
        Ref<GpuProgram> m_pointShadowProgram;

        std::array<LightShadowList, INT_CAST(LightType::Num)> m_lightShadowList;

        Ref<TaskScheduler> m_taskScheduler;
    };
}