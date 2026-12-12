#pragma once

#include "nexus/core/Identifier.h"
#include "EditorWidget.h"
#include "nexus/scene/Scene.h"
#include "nexus/scene/SceneManager.h"
#include "nexus/serialize/VariantData.h"
#include "nexus/container/HashSet.h"
#include "nexus/container/Array.h"

#include "sigslot/signal.hpp"

NXS_NAMESPACE
{
    class ContextMenu
    {
    public:
        struct Item
        {
            using Handler = std::function<void(const std::string&, VariantData& data)>;

            std::string name;
            Handler handler;
            Array<Item> children;
        };

        explicit ContextMenu(const char* name);
        void Open();
        void Close();
        void Update();

        VariantData data;
        Array<Item> items;

        std::function<void(ContextMenu&)> onOpen;
        std::function<void(ContextMenu&)> onClose;
    private:
        enum class State
        {
            None,
            ToOpen,
            Open,
        };
        State m_state = State::None;
        std::string m_name;
    };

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