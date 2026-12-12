#include "editor/widget/SceneGraphWidget.h"
#include "nexus/container/Array.h"
#include "nexus/scene/Camera.h"
#include "nexus/editor/EditorEvent.h"
#include "nexus/pattern/MessageBus.h"

#include "imgui.h"

USING_NAMESPACE_NXS;

static void ShowNewNodeMenu(Ref<SceneNode> parent)
{
    Array<std::string> nodeTypes;
    SceneNode::GetRegisteredNodeTypes(nodeTypes);
    if (nodeTypes.empty()) return;

    if (ImGui::BeginMenu("Add Child"))
    {
        for (const auto& type : nodeTypes)
        {
            Ref<SceneNode> child;
            if (ImGui::MenuItem(type.c_str())) {
                child = SceneNode::CreateChild(parent, type);
            }

            if (child) {
                child->Validate();
            }
        }
        ImGui::EndMenu();
    }
}

SceneGraphWidget::SceneGraphWidget(SceneManager& sceneManager)
    : EditorWidget("Scene Graph")
{
    SetCurrentScene(sceneManager.GetCurrentScene());
    sceneManager.sceneChangedCallback.connect([this] (Ref<Scene> prev, Ref<Scene> current) {
        SetCurrentScene(current);
    });

    auto& msgBus = MessageBus<std::string_view, nxs::Identifier>::Instance();
    m_nodePickingEvent = msgBus.Register(editor::PickNodeEvent, [&](Identifier id) {
        OnNodeSelected(id);
    });
}

SceneGraphWidget::~SceneGraphWidget()
{
    m_scene.reset();
    m_nodePickingEvent.disconnect();
}

void SceneGraphWidget::SetCurrentScene(Ref<Scene> scene)
{
    m_scene = scene;
    SelectNode(m_scene ? m_scene->GetId() : Identifier{});
}

Identifier SceneGraphWidget::GetSelectedNode() const
{
    return m_selectedNode;
}

void SceneGraphWidget::Draw_Internal(RenderSystem& renderSystem)
{
    if (!m_scene) return;
    DrawSceneNode(m_scene);
    ShowContextMenu();
}

void SceneGraphWidget::DrawSceneNode(Ref<SceneNode> node)
{
    if (!node) return;

    ImGui::PushID(&node);

    const auto nodeId = node->GetId();
    const void* treeNodeID = R_CAST<const void*>(CAST<intptr_t>(nodeId));
    ImGuiTreeNodeFlags nodeFlags = ImGuiTreeNodeFlags_SpanAvailWidth;
    nodeFlags |= node->HasChild() ? ImGuiTreeNodeFlags_OpenOnArrow : ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet;

    if (nodeId == m_selectedNode)
    {
        ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(127, 127, 80, 255));
        nodeFlags |= ImGuiTreeNodeFlags_Selected;
    }

    const bool isOpen = ImGui::TreeNodeEx(treeNodeID, nodeFlags, "%s", node->GetName().c_str());

    // Pop the custom color immediately after drawing the node.
    if (nodeId == m_selectedNode)
    {
        ImGui::PopStyleColor();
    }

    HandleInput(node);

    if (isOpen)
    {
        SceneNode::ChildList children;
        node->GetAllChildren(children);
        for (const auto& child : children)
        {
            DrawSceneNode(child);
        }
        ImGui::TreePop();
    }
    
    ImGui::PopID();
}

void SceneGraphWidget::DeleteNode(Ref<SceneNode> node)
{
    if (!node) return;
    SelectNode(Identifier{});
    node->RemoveFromParent();
}

void SceneGraphWidget::HandleInput(Ref<SceneNode> node)
{
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right))
    {
        SelectNode(node->GetId());
    }
}

void SceneGraphWidget::ShowContextMenu()
{
    if (!m_selectedNode.IsValid()) return;
    static const char* contexMenuID = "Scene Graph Context Menu";

    auto node = m_scene->FindChild(m_selectedNode, true);
    if (!node) return;

    bool closePopup = false;

    if (ImGui::BeginPopupContextWindow(contexMenuID, ImGuiPopupFlags_MouseButtonRight))
    {
        ShowNewNodeMenu(node);
        if (ImGui::MenuItem("Delete"))
        {
            DeleteNode(node);
            closePopup = true;
        }
        if (ImGui::MenuItem("Delete All Children"))
        {
            node->RemoveAllChildren();
            closePopup = true;
        }
        if (ImGui::MenuItem("Cancel"))
        {
            closePopup = true;
        }
        ImGui::EndPopup();
    }
    
    if (closePopup)
    {
        SelectNode(Identifier{});
    }
}

void SceneGraphWidget::SelectNode(Identifier id)
{
    static auto& msgBus = MessageBus<std::string_view, nxs::Identifier>::Instance();
    msgBus.Dispatch(editor::PickNodeEvent, id);

    OnNodeSelected(id);
}

void SceneGraphWidget::OnNodeSelected(Identifier id)
{
    m_selectedNode = id;
}