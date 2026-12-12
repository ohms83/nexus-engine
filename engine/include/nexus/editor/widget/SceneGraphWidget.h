#pragma once

#include "nexus/core/Identifier.h"
#include "EditorWidget.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/SceneManager.h"

#include "entt/entt.hpp"
#include "sigslot/signal.hpp"

NXS_NAMESPACE
{
    class SceneGraphWidget : public EditorWidget
    {
    public:
        // TODO: Change parameter to SceneManager.
        SceneGraphWidget(SceneManager& sceneManager);
        ~SceneGraphWidget();

        Identifier GetSelectedNode() const;

    protected:
        void Draw_Internal(RenderSystem& renderSystem) override;
        void SetCurrentScene(Ref<Scene> scene);
        void DrawSceneNode(Ref<SceneNode> node);
        void HandleInput(Ref<SceneNode> node);
        void ShowContextMenu();

    private:
        void SelectNode(Identifier id);
        void DeleteNode(Ref<SceneNode> node);

        void OnNodeSelected(Identifier id);

        Ref<Scene> m_scene;
        Identifier m_selectedNode{};
        sigslot::connection m_nodePickingEvent;
    };
}