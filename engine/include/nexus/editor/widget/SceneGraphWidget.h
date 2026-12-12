#pragma once

#include "ContextMenu.h"
#include "EditorWidget.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/SceneManager.h"
#include "nexus/container/HashSet.h"
#include "nexus/core/Identifier.h"

#include "sigslot/signal.hpp"
#include "imgui.h"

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

        void SetSelectedNodeStyle(Identifier id, ImGuiTreeNodeFlags& nodeFlags, bool& stylePushed);
        void SetContextNodeStyle(Identifier id, ImGuiTreeNodeFlags& nodeFlags, bool& stylePushed);
        void DrawEditNode(Ref<SceneNode> node);

        void OnNodeSelected(Identifier id);

        Ref<Scene> m_scene;
        Identifier m_selectedNode{};
        Identifier m_contextNode{};
        Ptr<ContextMenu> m_contextMenu;
        sigslot::connection m_nodePickingEvent;
        HashSet<Identifier> m_revealAncestors;
        std::string m_editingName;
        bool m_revealPending = false;
        bool m_nameEdit = false;
        bool m_treeItemHovered = false;
        bool m_windowHovered = false;
        int m_mouseClick = 0;
    };
}