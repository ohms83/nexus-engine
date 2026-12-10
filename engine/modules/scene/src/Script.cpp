#include "nexus/scene/Script.h"

USING_NAMESPACE_NXS;

Script::Script()
{
    // To call OnEnable on the first frame.
    // The lambda will be cleared after the first call or OnEnable is called.
    m_firstFrameEnable = [&]() {
        OnEnable();
    };
}

Script::Script(Ref<SceneNode> owner)
    : m_owner(owner)
{
    // To call OnEnable on the first frame.
    // The lambda will be cleared after the first call or OnEnable is called.
    m_firstFrameEnable = [&]() {
        OnEnable();
    };
}

void Script::Begin()
{
    // Call OnEnable on the first frame if needed.
    if (m_firstFrameEnable) m_firstFrameEnable();
    OnBegin();
    m_firstFrame = false;
    m_firstFrameEnable = nullptr;
}

void Script::Enable(bool enable)
{
    if (m_enable != enable)
    {
        m_enable = enable;
        m_firstFrameEnable = nullptr;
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

VariantData Script::Serialize() const
{
    VariantData data;
    data["priority"] = INT_CAST(m_priority);
    return data;
}

bool Script::Deserialize(const VariantData& data)
{
    m_priority = UINT_CAST(data["priority"].GetInt());
    return true;
}
