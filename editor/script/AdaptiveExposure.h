#pragma once

#include "nexus/scene/Script.h"
#include "nexus/task/TaskScheduler.h"

NXS_NAMESPACE
{
    class RenderTarget;

    class AdaptiveExposure : public Script
    {
        IMPLEMENT_REFLECTION(AdaptiveExposure, Script);
    public:
        using Base = Script;

        void AcceptReflector(IReflector& reflector) override;
        MAYBE_UNUSED VariantData Serialize() const override;
        MAYBE_UNUSED bool Deserialize(const VariantData& data) override;

    private:
        void OnEnable() override;
        void OnDisable() override;
        void OnUpdate(float dt) override;

        void SampleLuminance();

        float m_adaptiveExposureTarget = 0.18f;
        float m_adaptiveExposureSpeed = 1.0f;
        float m_sampleRate = 1.0f;
        float m_averageLuminance = 0;
        WeakRef<const RenderTarget> m_screenBuffer;
        TaskID m_sampleLuminanceTask = NXS_INVALID_ID;
    };
}