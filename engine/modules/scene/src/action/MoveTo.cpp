#include "nexus/scene/action/MoveTo.h"
#include "nexus/math/MathUtil.h"

USING_NAMESPACE_NXS;

MoveTo::MoveTo(
    Ref<SceneNode> actor,
    const glm::vec3& target,
    float seconds,
    Math::EasingMode easeMode,
    Ref<ITimeSource> timeSource)
    : Action(actor, timeSource)
    , m_interpolator(
        actor == nullptr ? glm::vec3(0.f) : actor->GetGlobalPosition(),
        target,
        seconds,
        easeMode)
{
}

bool MoveTo::Update_Implement(Ref<SceneNode> actor, float dt)
{
    const float elapsed = FLOAT_CAST(GetElapsed());
    const float progress = m_interpolator.EasingStep(elapsed);
    actor->SetPosition(m_interpolator.Lerp(elapsed));
    return progress < 1.f;
}
