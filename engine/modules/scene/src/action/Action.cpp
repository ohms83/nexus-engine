#include "nexus/scene/action/Action.h"
#include "nexus/time/StandardTimeSource.h"

USING_NAMESPACE_NXS;

Action::Action(Ref<SceneNode> actor, Ref<ITimeSource> timeSource)
    : m_actor(actor)
    , m_timeSource(timeSource)
{
    if (!m_timeSource)
    {
        m_timeSource = NewRef<StandardTimeSource>();
    }
    m_lastTick = m_timeSource->Now();
}

bool Action::Update()
{
    auto actor = m_actor.lock();
    if (!actor || !m_timeSource) return false;

    const double now = m_timeSource->Now();
    const double dt = now  - m_lastTick;
    m_lastTick = now;
    m_elapsed += dt;
    return Update_Implement(actor, dt);
}