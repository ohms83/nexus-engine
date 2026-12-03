#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/reflection/Reflection.h"

NXS_NAMESPACE
{
    class SceneNode;

    class Script : public IReflectable
    {
        IMPLEMENT_REFLECTION(Script)
    public:
        Script() = default;
        explicit Script(Ref<SceneNode> owner) : m_owner(owner) {}
        virtual ~Script() = default;

        void Update(float dt)
        {
            if (!m_enable) return;
            if (m_firstFrame)
            {
                OnEnable();
                Begin();
                m_firstFrame = false;
            }
            OnUpdate(dt);
        };

        void Enable(bool enable);

        void AcceptReflector(IReflector& r) override;

        void SetOwner(Ref<SceneNode> owner) { m_owner = owner; }
        Ref<const SceneNode> GetOwner() const { return m_owner; }
        Ref<SceneNode> GetOwner() { return m_owner; }

        void SetPriority(uint32_t priority) { m_priority = priority; }
        uint32_t GetPriority() const { return m_priority; }

    private:
        virtual void Begin() {}
        virtual void OnEnable() {}
        virtual void OnDisable() {}
        virtual void OnUpdate(float dt) {}

        uint32_t m_priority = 0;
        Ref<SceneNode> m_owner;
        bool m_enable = true;
        bool m_firstFrame = true;
    };
}