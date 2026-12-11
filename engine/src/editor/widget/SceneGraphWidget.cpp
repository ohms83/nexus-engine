#include "editor/widget/SceneGraphWidget.h"
#include "nexus/container/Array.h"
#include "nexus/scene/Camera.h"
#include "nexus/editor/EditorEvent.h"
#include "nexus/pattern/MessageBus.h"

#include "imgui.h"

USING_NAMESPACE_NXS;

ContextMenu::ContextMenu(const char* name)
    : m_name(name)
{
    // Initialize data as a map.
    data = VariantData::Map {};
}

void ContextMenu::Open()
{
    m_state = State::ToOpen;
    if (onOpen) onOpen(*this);
}

void ContextMenu::Close()
{
    m_state = State::None;
    if (onClose) onClose(*this);
}

void ContextMenu::Update()
{
    if (m_state == State::None) return;

    const auto menuId = m_name.c_str();
    if (m_state == State::ToOpen) {
        ImGui::OpenPopup(menuId);
        m_state = State::Open;
    }

    if (ImGui::BeginPopup(menuId))
    {
        for (const auto& item : items)
        {
            if (ImGui::MenuItem(item.name.c_str())) {
                item.handler(data);
            }
        }

        ImGui::EndPopup();
    }
    if (!ImGui::IsPopupOpen(menuId)) {
        Close();
    }
}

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

    m_contextMenu = NewPtr<ContextMenu>("Scene Graph Context Menu");
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Delete",
        .handler = [&](VariantData& data) {
            if (m_contextNode == NXS_INVALID_ID) return;
            auto node = SceneNode::FindNode(m_contextNode);
            if (!node) return;
            DeleteNode(node->GetSelf());
        }
    });
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Delete All Children",
        .handler = [&](VariantData& data) {
            if (m_contextNode == NXS_INVALID_ID) return;
            auto node = SceneNode::FindNode(m_contextNode);
            if (!node) return;
            node->RemoveAllChildren();
        }
    });
    m_contextMenu->items.emplace_back(ContextMenu::Item {
        .name = "Cancel",
        .handler = [&](VariantData& data) {}
    });
    m_contextMenu->onClose = [&](ContextMenu& menu) {
        m_contextNode = NXS_INVALID_ID;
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
    SelectNode(m_scene ? m_scene->GetId() : NXS_INVALID_ID);
}

Identifier SceneGraphWidget::GetSelectedNode() const
{
    return m_selectedNode;
}

void SceneGraphWidget::Draw_Internal(RenderSystem& renderSystem)
{
    if (!m_scene) return;
    DrawSceneNode(m_scene);
    m_contextMenu->Update();
}

void SceneGraphWidget::DrawSceneNode(Ref<SceneNode> node)
{
    if (!node) return;

    ImGui::PushID(&node);

    const auto nodeId = node->GetId();
    const void* treeNodeID = (void*)((intptr_t)nodeId);
    ImGuiTreeNodeFlags nodeFlags = ImGuiTreeNodeFlags_SpanAvailWidth;
    nodeFlags |= node->HasChild() ? ImGuiTreeNodeFlags_OpenOnArrow : ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet;

    if (nodeId == m_selectedNode)
    {
        ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(127, 127, 80, 255));
        nodeFlags |= ImGuiTreeNodeFlags_Selected;
    }
    else if (nodeId == m_contextNode)
    {
        ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(80, 80, 127, 255));
        nodeFlags |= ImGuiTreeNodeFlags_Selected;
    }

    if (m_revealPending && m_revealAncestors.contains(nodeId))
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    const bool isOpen = ImGui::TreeNodeEx(treeNodeID, nodeFlags, "%s", node->GetName().c_str());

    // Pop the custom color immediately after drawing the node.
    if (nodeId == m_selectedNode)
    {
        ImGui::PopStyleColor();
    }
    else if (nodeId == m_contextNode)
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
        SelectNode(NXS_INVALID_ID);
    }
    node->RemoveFromParent();
}

void SceneGraphWidget::HandleInput(Ref<SceneNode> node)
{
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        SelectNode(node->GetId());
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup) &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Right))
    {
        m_contextNode = node->GetId();
        m_contextMenu->Open();
    }
}

void SceneGraphWidget::ShowContextMenu()
{
    // if (m_contextMenu->node == NXS_INVALID_ID) return;
    // static const char* contexMenuID = "Scene Graph Context Menu";

    // auto node = m_scene->FindChild(m_contextMenu->node, true);
    // if (!node) return;

    // if (m_contextMenu->toOpen)
    // {
    //     ImGui::OpenPopup(contexMenuID);
    //     m_contextMenu->toOpen = false;
    // }

    // if (ImGui::BeginPopupContextWindow(contexMenuID, ImGuiPopupFlags_MouseButtonRight))
    // {
    //     ShowNewNodeMenu(node);
    //     if (ImGui::MenuItem("Delete"))
    //     {
    //         DeleteNode(node);
    //         closePopup = true;
    //     }
    //     if (ImGui::MenuItem("Delete All Children"))
    //     {
    //         node->RemoveAllChildren();
    //         closePopup = true;
    //     }
    //     if (ImGui::MenuItem("Cancel"))
    //     {
    //         closePopup = true;
    //     }
    //     ImGui::EndPopup();
    // }
    
    // if (closePopup)
    // {
    //     m_contextNode = NXS_INVALID_ID;
    // }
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