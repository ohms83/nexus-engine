#include "nexus/scene/Script.h"

USING_NAMESPACE_NXS;

void Script::Enable(bool enable)
{
    if (m_enable != enable)
    {
        m_enable = enable;
        if (enable) OnEnable();
        else OnDisable();
    }
}

void Script::AcceptReflector(IReflector& r)
{
    bool enable = m_enable;
    r.SetMarker(ClassName());
    if (r.VisitBool("Enable", enable)) {
        Enable(enable);
    }
    r.Visit("Priority", m_priority);
}