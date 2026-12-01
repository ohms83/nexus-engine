//
// Created by nutta on 8/17/2025.
//
#include "nexus/scene/Light.h"
#include "nexus/math/Matrix.h"
#include "nexus/graphics/RenderSystem.h"

USING_NAMESPACE_NXS;

#define DEFAULT_CUTOFF 10.f

static uint32_t s_numLight = 0;

DEFINE_LOG(Light);

DirectionalLight::DirectionalLight(Ref<entt::registry>  registry, std::string name)
    : SceneNode(registry, name)
{
    if (name.empty())
    {
        name = std::format("DirectionalLight_{}", s_numLight++);
        SetName(name);
    }
    AddComponent<DirectLightComponent>();
}

ShadowMap& DirectionalLight::BindShadowMap(RenderSystem& rs)
{
    if (!m_shadowMapCreated)
    {
        const auto& factory = rs.GetGpuResourceFactory();
        m_shadowMap.lightId = GetId();
        m_shadowMap.mapType = TextureKind::Texture2D;
        m_shadowMap.shadowBuffer = factory.CreateRenderTarget(
            TextureDescription::DepthTextureDesc(2048, 2048));
        m_shadowMapCreated = true;
        if (!m_shadowMap.shadowBuffer)
        {
            LOG_ERROR(LogLight, "Failed to create shadow buffer!!");
            return m_shadowMap;
        }
    }
    m_shadowMap.shadowBuffer->Bind(rs);
    return m_shadowMap;
}

void DirectionalLight::UnbindShadowMap(RenderSystem& rs)
{
    if (m_shadowMapCreated)
    {
        m_shadowMap.shadowBuffer->Unbind(rs);
    }
}

PointLight::PointLight(Ref<entt::registry>  registry, std::string name)
    : SceneNode(registry, name)
{
    if (name.empty())
    {
        name = std::format("PointLight_{}", s_numLight++);
        SetName(name);
    }

    auto lightComp = AddComponent<PointLightComponent>();
    lightComp->properties.cutoffRange = DEFAULT_CUTOFF;
}

ShadowMap& PointLight::BindShadowMap(RenderSystem& rs)
{
    if (!m_shadowMapCreated)
    {
        const auto& factory = rs.GetGpuResourceFactory();
        m_shadowMap.lightId = GetId();
        m_shadowMap.mapType = TextureKind::TextureCube;
        m_shadowMap.shadowBuffer = factory.CreateRenderTarget(
            TextureDescription::DepthCubeTextureDesc(2048, 2048));
        m_shadowMapCreated = true;
        if (!m_shadowMap.shadowBuffer)
        {
            LOG_ERROR(LogLight, "Failed to create shadow buffer!!");
            return m_shadowMap;
        }
    }
    m_shadowMap.shadowBuffer->Bind(rs);
    return m_shadowMap;
}
void PointLight::UnbindShadowMap(RenderSystem& rs)
{
    if (m_shadowMapCreated)
    {
        m_shadowMap.shadowBuffer->Unbind(rs);
    }
}