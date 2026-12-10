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

        void OnLeftMouseUp(float x, float y);
        void OnRightMouseUp(float x, float y);
        void OnMouseMove(float x, float y);
        void ReleaseSelectedNode();

        WeakRef<SceneManager> m_sceneManager;
        WeakRef<InputManager> m_inputManager;
        SceneNode* m_selectedNode = nullptr;
        bool m_mouseDown = false;
        bool m_mouseMove = false;
        sigslot::connection m_inputEvent;
    };
}