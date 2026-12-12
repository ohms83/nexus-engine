#include "editor/widget/SceneGraphWidget.h"
#include "nexus/container/Array.h"
#include "nexus/scene/Camera.h"
#include "nexus/editor/EditorEvent.h"
#include "nexus/pattern/MessageBus.h"

#include "imgui/misc/cpp/imgui_stdlib.h"

USING_NAMESPACE_NXS;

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

    m_contextMenu = NewPtr<ContextMenu>("Scene Graph Context Menu");
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Add Child",
        .handler = [&](const std::string&, VariantData&) {},
        .children = BuildAddChildSubmenu()
    });
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Delete",
        .handler = [&](const std::string&, VariantData&) {
            if (!m_contextNode.IsValid()) return;
            auto node = SceneNode::FindNode(m_contextNode);
            if (!node) return;
            DeleteNode(node->GetSelf());
        }
    });
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Delete All Children",
        .handler = [&](const std::string&, VariantData&) {
            if (!m_contextNode.IsValid()) return;
            auto node = SceneNode::FindNode(m_contextNode);
            if (!node) return;
            node->RemoveAllChildren();
        }
    });
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Cancel",
        .handler = [&](const std::string&, VariantData&) {}
    });
    m_contextMenu->onClose = [&](ContextMenu& menu) {
        m_contextNode.Invalidate();
    };
}

SceneGraphWidget::~SceneGraphWidget()
{
    m_scene.reset();
    m_nodePickingEvent.disconnect();
}

void SceneGraphWidget::SetCurrentScene(Ref<Scene> scene)
{
    m_scene = scene;
    SelectNode(Identifier{});
}

Identifier SceneGraphWidget::GetSelectedNode() const
{
    return m_selectedNode;
}

void SceneGraphWidget::Draw_Internal(RenderSystem& renderSystem)
{
    if (!m_scene) return;

    m_treeItemHovered = false;
    m_windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows |
                                             ImGuiHoveredFlags_AllowWhenBlockedByPopup);

    DrawSceneNode(m_scene);
    m_contextMenu->Update();

    const bool mouseLeftOrRightClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                                         ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    if (m_nameEdit && mouseLeftOrRightClicked)
    {
        if (!m_windowHovered || !m_treeItemHovered)
        {
            m_nameEdit = false;
            m_editingName.clear();
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && ImGui::IsWindowFocused())
    {
        if (auto editNode = SceneNode::FindNode(m_selectedNode); editNode)
        {
            m_nameEdit = true;
            m_editingName = editNode->GetName();
        }
    }
}

void SceneGraphWidget::DrawSceneNode(Ref<SceneNode> node)
{
    if (!node) return;

    ImGui::PushID(&node);

    const auto nodeId = node->GetId();
    const void* treeNodeID = R_CAST<const void*>(CAST<intptr_t>(nodeId));
    ImGuiTreeNodeFlags nodeFlags = ImGuiTreeNodeFlags_SpanAvailWidth;
    nodeFlags |= node->HasChild() ? ImGuiTreeNodeFlags_OpenOnArrow : ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet;

    const bool editing = m_nameEdit && nodeId == m_selectedNode;
    nodeFlags |= editing ? ImGuiTreeNodeFlags_AllowOverlap : 0;

    bool stylePushed = false;
    if (!editing)
    {
        SetSelectedNodeStyle(nodeId, nodeFlags, stylePushed);
        SetContextNodeStyle(nodeId, nodeFlags, stylePushed);
    }

    if (m_revealPending && m_revealAncestors.contains(nodeId))
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    const char* name = editing ? "" : node->GetName().c_str();
    const bool isOpen = ImGui::TreeNodeEx(treeNodeID, nodeFlags, "%s", name);

    // Pop the custom color immediately after drawing the node.
    if (stylePushed)
    {
        ImGui::PopStyleColor();
    }

    if (m_revealPending && nodeId == m_selectedNode)
    {
        if (!ImGui::IsItemVisible()) {
            ImGui::SetScrollHereY(0.5f);
        }
        m_revealPending = false;
    }

    HandleInput(node);

    if (editing) {
        DrawEditNode(node);
    }

    m_treeItemHovered |= ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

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

    if (node->GetId() == m_selectedNode)
    {
        SelectNode(Identifier{});
    }
    node->RemoveFromParent();
}

void SceneGraphWidget::SetSelectedNodeStyle(const Identifier id, ImGuiTreeNodeFlags& nodeFlags, bool& stylePushed)
{
    // If the style has already changed, don't override it.
    if (stylePushed || id != m_selectedNode) return;
    ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(127, 127, 80, 255));
    nodeFlags |= ImGuiTreeNodeFlags_Selected;
    stylePushed = true;
}

void SceneGraphWidget::SetContextNodeStyle(const Identifier id, ImGuiTreeNodeFlags& nodeFlags, bool& stylePushed)
{
    // If the style has already changed, don't override it.
    if (stylePushed || id != m_contextNode) return;
    ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(80, 80, 127, 255));
    nodeFlags |= ImGuiTreeNodeFlags_Selected;
    stylePushed = true;
}

void SceneGraphWidget::DrawEditNode(Ref<SceneNode> node)
{
    ImGui::SameLine();
    // ImGui::SetCursorScreenPos(ImVec2(rowPos.x + ImGui::GetTreeNodeToLabelSpacing(), rowPos.y));

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
    const auto flags = ImGuiInputTextFlags_AutoSelectAll |
                       ImGuiInputTextFlags_EnterReturnsTrue;
    if (ImGui::InputText("##Rename", &m_editingName, flags))
    {
        node->SetName(m_editingName);
        m_nameEdit = false;
    }
    ImGui::PopStyleVar();
}

void SceneGraphWidget::HandleInput(Ref<SceneNode> node)
{
    if (!node) return;

    const auto id = node->GetId();
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && id != m_selectedNode && !ImGui::IsItemToggledOpen())
    {
        SelectNode(id);
        m_nameEdit = false;
        m_editingName.clear();
    }

    const bool itemHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);
    if (itemHovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
    {
        m_contextNode = id;
        m_contextMenu->Open();
    }
}

Array<ContextMenu::Item> SceneGraphWidget::BuildAddChildSubmenu()
{
    Array<std::string> nodeTypes;
    SceneNode::GetRegisteredNodeTypes(nodeTypes);
    if (nodeTypes.empty()) return {};

    Array<ContextMenu::Item> subMenuItems;
    auto addChildFunc = [&](const std::string& name, VariantData&) {
        auto parent = SceneNode::FindNode(m_contextNode);
        if (!parent) return;
        auto child = SceneNode::CreateChild(parent->GetSelf(), name);
        if (child) child->Validate();
    };

    for (auto type : nodeTypes)
    {
        subMenuItems.emplace_back(ContextMenu::Item {
            .name = type,
            .handler = addChildFunc
        });
    }
    return subMenuItems;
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
    m_revealAncestors.clear();
    m_revealPending = false;

    if (!m_scene || id == NXS_INVALID_ID) return;

    SceneNode* selected;
    if (m_scene->GetId() == id) {
        selected = m_scene.get();
    }
    else {
        selected = SceneNode::FindNode(id);
    }

    if (!selected) return;

    selected->VisitAncestors([&](SceneNode& node) {
        m_revealAncestors.insert(node.GetId());
    });
    m_revealPending = true;
}