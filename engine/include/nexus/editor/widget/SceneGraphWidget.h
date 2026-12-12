#pragma once

#include "ContextMenu.h"
#include "EditorWidget.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/SceneManager.h"
#include "nexus/container/HashSet.h"
#include "nexus/core/Identifier.h"

#include "sigslot/signal.hpp"

NXS_NAMESPACE
{
    class SceneGraphWidget : public EditorWidget
    {
    public:
        SceneGraphWidget(SceneManager& sceneManager);
        ~SceneGraphWidget();

        Identifier GetSelectedNode() const;

    protected:
        void Draw_Internal(RenderSystem& renderSystem) override;
        void SetCurrentScene(Ref<Scene> scene);
        void DrawSceneNode(Ref<SceneNode> node);
        void HandleInput(Ref<SceneNode> node);
        Array<ContextMenu::Item> BuildAddChildSubmenu();

    private:
        void SelectNode(Identifier id);
        void DeleteNode(Ref<SceneNode> node);

        void OnNodeSelected(Identifier id);

        Ref<Scene> m_scene;
        Identifier m_selectedNode{};
        Identifier m_contextNode{};
        Ptr<ContextMenu> m_contextMenu;
        sigslot::connection m_nodePickingEvent;
        HashSet<Identifier> m_revealAncestors;
        bool m_revealPending = false;
    };
}