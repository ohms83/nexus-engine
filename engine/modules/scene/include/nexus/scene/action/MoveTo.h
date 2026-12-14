#pragma once

#include "Action.h"
#include "nexus/math/Interpolate.h"
#include "nexus/math/Math.h"

NXS_NAMESPACE
{
    class MoveTo : public Action
    {
    public:
        explicit MoveTo(
            Ref<SceneNode> actor,
            const glm::vec3& target,
            float seconds,
            Math::EaseFunc easeFunc = Math::EaseFunc::Linear,
            Ref<ITimeSource> timeSource = nullptr);

    private:
        float GetNormalizedElapsed() const
        {
            if (Math::AlmostZero(m_moveTime)) {
                return 1;
            }
            return glm::clamp(FLOAT_CAST(GetElapsed()) / m_moveTime, 0.f, 1.f);
        }

        bool Update_Implement(Ref<SceneNode> actor, float dt) override;

        glm::vec3 m_origin;
        glm::vec3 m_target;
        float m_moveTime = 0;
        std::function<float()> m_easeFunction;
    };
}