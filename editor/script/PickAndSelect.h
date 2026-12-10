#pragma once

#include "nexus/Nexus.h"

NXS_NAMESPACE
{
    class PickAndSelect : public Script
    {
        IMPLEMENT_REFLECTION(PickAndSelect, Script)
    public:
        PickAndSelect();
        explicit PickAndSelect(Ref<SceneManager> sceneManager, Ref<InputManager> inputManager);

    private:
        virtual void OnEnable() override;
        virtual void OnDisable() override;
        virtual void OnUpdate(float dt) override;

        void OnLeftMouseDown(float x, float y);
        void OnRightMouseDown(float x, float y);
        void ReleaseSelectedNode();

        WeakRef<SceneManager> m_sceneManager;
        WeakRef<InputManager> m_inputManager;
        SceneNode* m_selectedNode = nullptr;
        sigslot::connection m_inputEvent;
    };
}