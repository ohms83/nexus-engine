#include "nexus/scene/script/AdaptiveExposure.h"

#include "nexus/scene/SceneManager.h"
#include "nexus/scene/renderer/SceneRenderer.h"
#include "nexus/scene/component/CameraComponent.h"

#include "nexus/task/IntervalTask.h"
#include "nexus/graphics/RenderTarget.h"
#include "nexus/graphics/TextureProxy.h"
#include "nexus/math/Math.h"
#include "nexus/Engine.h"

USING_NAMESPACE_NXS;

DEFINE_LOG(AdaptiveExposure);

void AdaptiveExposure::AcceptReflector(IReflector& reflector)
{
    // reflector.SetMarker("Adpative Exposure");
    Base::AcceptReflector(reflector);
    reflector.VisitFloat("Exposure Target", m_adaptiveExposureTarget);
    reflector.VisitFloat("Exposure Speed", m_adaptiveExposureSpeed);
    reflector.VisitFloat("Sample Rate", m_sampleRate);

    reflector.SetReadOnlyFlag(true);
    reflector.VisitFloat("Average Luminance", m_averageLuminance);
    reflector.SetReadOnlyFlag(false);
}

VariantData AdaptiveExposure::Serialize() const
{
    VariantData data;
    data["exposure_target"] = m_adaptiveExposureTarget;
    data["exposure_speed"] = m_adaptiveExposureSpeed;
    data["sample_rate"] = m_sampleRate;
    return data;
}

bool AdaptiveExposure::Deserialize(const VariantData& data)
{
    m_adaptiveExposureTarget = data["exposure_target"].GetFloat();
    m_adaptiveExposureSpeed = data["exposure_speed"].GetFloat();
    m_sampleRate = data["sample_rate"].GetFloat();
    return true;
}

void AdaptiveExposure::OnEnable()
{
    if (!GetOwner()->GetComponent<CameraComponent>())
    {
        // Can't attach this script to a non-camera node.
        Enable(false);
        return;
    }

    auto taskScheduler = Engine::Instance().GetTaskScheduler();
    auto updateLuminanceTask = NewRef<IntervalTask>(m_sampleRate, [&]() {
        SampleLuminance();
        return true;
    });
    m_sampleLuminanceTask = taskScheduler->ScheduleTask(
        updateLuminanceTask,
        TaskScheduler::UpdatePhase::PostRender);
}

void AdaptiveExposure::OnDisable()
{
    auto taskScheduler = Engine::Instance().GetTaskScheduler();
    taskScheduler->StopTask(m_sampleLuminanceTask);
    m_sampleLuminanceTask = NXS_INVALID_ID;
}

void AdaptiveExposure::OnUpdate(float dt)
{
    if (!std::isfinite(m_averageLuminance) || m_averageLuminance <= 0.0f) return;

    auto& cameraComp = *GetOwner()->GetComponent<CameraComponent>();
    const float targetExposure = m_adaptiveExposureTarget / m_averageLuminance;
    if (!Math::Approx(targetExposure, cameraComp.exposure))
    {
        const float clampedTargetExposure = std::clamp(targetExposure, 0.05f, 20.0f);
        const float blend = m_adaptiveExposureSpeed <= 0.0f
            ? 1.0f
            : 1.0f - std::exp(-dt * m_adaptiveExposureSpeed);

        cameraComp.exposure += (clampedTargetExposure - cameraComp.exposure) * blend;
    }
}

void AdaptiveExposure::SampleLuminance()
{
    ZoneScopedN("AdaptiveExposure_SampleLuminance");
    auto buffer = m_screenBuffer.lock();
    if (!buffer)
    {
        auto scene = Engine::Instance().GetSceneManager()->GetCurrentScene();
        if (!scene) return;

        auto renderer = Engine::Instance().GetSceneManager()->GetRenderer();
        m_screenBuffer = renderer->GetOffscreenBuffer();
        buffer = m_screenBuffer.lock();

        // If the buffer is still can't be retrieved, return immediately.
        if (!buffer)
        {
            LOG_ERROR(LogAdaptiveExposure, "Failed to retrieve offscreen buffer!!");
            return;
        }
    }
    const auto hdrTexture = buffer->GetColorTextureProxy();
    if (!hdrTexture)
    {
        LOG_ERROR(LogAdaptiveExposure, "The offscreen buffer doesn't have a color target!!");
        return;
    }

    hdrTexture->Bind();
    hdrTexture->GenerateMipmaps();

    glm::vec4 color {0};
    const auto& desc = hdrTexture->GetDescription();
    hdrTexture->ReadTexel(desc.numMips - 1, &color, sizeof(glm::vec4));

    hdrTexture->Unbind();

    m_averageLuminance =
        0.2126f * std::max(0.0f, color.r) +
        0.7152f * std::max(0.0f, color.g) +
        0.0722f * std::max(0.0f, color.b);
}