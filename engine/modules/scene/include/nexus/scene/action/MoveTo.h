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
            Math::EasingMode easeFunc = Math::EasingMode::Linear,
            Ref<ITimeSource> timeSource = nullptr);

    private:
        bool Update_Implement(Ref<SceneNode> actor, float dt) override;

        Math::Interpolator<glm::vec3> m_interpolator;
    };
}