#include "nexus/scene/action/MoveTo.h"
#include "nexus/math/MathUtil.h"

USING_NAMESPACE_NXS;

MoveTo::MoveTo(
    Ref<SceneNode> actor,
    const glm::vec3& target,
    float seconds,
    Math::EaseFunc easeFunc,
    Ref<ITimeSource> timeSource)
    : Action(actor, timeSource)
    , m_target(target)
    , m_moveTime(seconds)
{
    if (actor == nullptr) return;
    m_origin = actor->GetGlobalPosition();

    switch(easeFunc)
    {
    case Math::EaseFunc::Linear:
        m_easeFunction = [&]() {
            return glm::linearInterpolation(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::Smooth:
        m_easeFunction = [&]() {
            return glm::smoothstep(0.f, m_moveTime, FLOAT_CAST(GetElapsed()));
        };
        break;
    case Math::EaseFunc::QuadricEaseIn:
        m_easeFunction = [&]() {
            return glm::quadraticEaseIn(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuadricEaseOut:
        m_easeFunction = [&]() {
            return glm::quadraticEaseOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuadricEaseInOut:
        m_easeFunction = [&]() {
            return glm::quadraticEaseInOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::CubicEaseIn:
        m_easeFunction = [&]() {
            return glm::cubicEaseIn(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::CubicEaseOut:
        m_easeFunction = [&]() {
            return glm::cubicEaseOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::CubicEaseInOut:
        m_easeFunction = [&]() {
            return glm::cubicEaseInOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuarticEaseIn:
        m_easeFunction = [&]() {
            return glm::quarticEaseIn(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuarticEaseOut:
        m_easeFunction = [&]() {
            return glm::quarticEaseOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuarticEaseInOut:
        m_easeFunction = [&]() {
            return glm::quarticEaseInOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuinticEaseIn:
        m_easeFunction = [&]() {
            return glm::quinticEaseIn(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuinticEaseOut:
        m_easeFunction = [&]() {
            return glm::quinticEaseOut(GetNormalizedElapsed());
        };
        break;
    case Math::EaseFunc::QuinticEaseInOut:
        m_easeFunction = [&]() {
            return glm::quinticEaseInOut(GetNormalizedElapsed());
        };
        break;
    default:
        break;
    }
}

bool MoveTo::Update_Implement(Ref<SceneNode> actor, float dt)
{
    const auto x = m_easeFunction();
    auto newPos = glm::mix(m_origin, m_target, x);
    // TODO: Set global position
    actor->SetPosition(newPos);
    return x < 1.f;
}