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

        struct DirectLightShadowList
        {
            std::mutex mutex;
            Array<LightShadowInfo> infoList;
            const Scene* scene = nullptr;
            bool prepared = false;
        };

        struct ShadowBounds
        {
            glm::vec3 center;
            float radius;
        };

        struct DirectionalLightInput
        {
            Identifier lightId;
            glm::vec3 direction;
            std::string name;
        };

        struct DirectShadowInput
        {
            const Scene* scene = nullptr;
            Array<DirectionalLightInput> lights;
            Array<ShadowMesh> shadowMeshes;
            Array<ShadowBounds> receivers;
            Array<ShadowBounds> casters;
            glm::vec3 receiverBoundsMin;
            glm::vec3 receiverBoundsMax;
        };

        struct PointShadowCandidate
        {
            ShadowMesh shadowMesh;
            Sphere bound;
        };

        struct PointLightInput
        {
            Identifier lightId;
            glm::vec3 position;
            float farPlane;
            bool cullCandidates;
            Array<PointShadowCandidate> candidates;
        };

        struct PointShadowInput
        {
            const Scene* scene = nullptr;
            Array<PointLightInput> lights;
        };

        struct PointShadowInfo
        {
            Identifier lightId;
            glm::vec3 position;
            float farPlane;
            std::array<glm::mat4, 6> lightSpaceMatrices;
            Array<ShadowMesh> shadowMeshes;
        };

        struct PointShadowList
        {
            std::mutex mutex;
            Array<PointShadowInfo> infoList;
            const Scene* scene = nullptr;
            bool prepared = false;
        };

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

        DirectShadowInput GatherDirectLightData(const Scene& scene);
        void ProcessDirectLightData(const DirectShadowInput& input);
        PointShadowInput GatherPointLightData(const Scene& scene);
        void ProcessPointLightData(const PointShadowInput& input);
        void ComputeLightSpaceMatrix(
            LightShadowInfo& lightInfo,
            const DirectionalLightInput& light,
            const DirectShadowInput& shadow);

        bool m_shadowMapRendered = false;
        Ref<GpuProgram> m_directShadowProgram;
        Ref<GpuProgram> m_pointShadowProgram;

        DirectLightShadowList m_directShadowList;
        PointShadowList m_pointShadowList;
        DirectShadowInput m_directShadowInput;
        PointShadowInput m_pointShadowInput;

        Ref<TaskScheduler> m_taskScheduler;
    };
}