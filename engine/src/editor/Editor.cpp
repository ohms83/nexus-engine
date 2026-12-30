//
// Created by nutta on 7/9/2025.
//

#include "editor/Editor.h"
#include "nexus/graphics/RenderSystem.h"
#include "nexus/editor/EditorEvent.h"
#include "nexus/editor/TransformGizmo.h"
#include "nexus/pattern/MessageBus.h"
#include "nexus/scene/SceneView.h"
#include "Application.h"

#include "imgui.h"
#include "ImGuizmo.h"
#include "glm/gtc/type_ptr.hpp"
#include "tracy/Tracy.hpp"

#include <cmath>

USING_NAMESPACE_NXS;

DEFINE_LOG(Editor);

Editor::Editor(Application& parentApp)
    : m_parentApp(parentApp)
{
    m_menu = std::make_unique<Menu>(*this);
    auto& bus = MessageBus<std::string_view, Identifier>::Instance();
    m_nodePickingEvent = bus.Register(editor::PickNodeEvent, [this](Identifier id) {
        m_selectedNode = id;
    });
}

Editor::~Editor()
{
    m_nodePickingEvent.disconnect();
    Clear();
}

WindowContext Editor::GetWindowContext() const
{
    return m_parentApp.GetWindowContext();
}

// ReSharper disable once CppMemberFunctionMayBeStatic
void Editor::Update()
{
    ZoneScopedN("Editor_Update");
    m_menu->Update();
    UpdateWidgets();
}

void Editor::Draw(RenderSystem& renderSystem)
{
    ZoneScopedN("Editor_Draw");
    m_menu->Draw(renderSystem);
    DrawWidgets(renderSystem);
    DrawTransformGizmo();
}

void Editor::DrawTransformGizmo()
{
    const auto cancelDrag = [] {
        ImGuizmo::Enable(false);
        ImGuizmo::Enable(true);
    };
    if (m_gizmoNode != m_selectedNode)
    {
        cancelDrag();
        m_gizmoNode = m_selectedNode;
    }

    const auto scene = m_parentApp.GetSceneManager().GetCurrentScene();
    if (!scene || !m_selectedNode.IsValid())
    {
        cancelDrag();
        return;
    }

    const auto node = scene->GetId() == m_selectedNode
        ? scene : scene->FindChild(m_selectedNode, true);
    if (!node)
    {
        cancelDrag();
        return;
    }

    const ISceneView* screenView = nullptr;
    for (const auto view : ISceneView::GetViewRegistry())
    {
        const auto viewNode = view->GetViewNode();
        if (view->GetRenderTarget() ||
            (viewNode && (!viewNode->IsActive() || viewNode->GetRegistry() != scene->GetRegistry())))
        {
            continue;
        }
        screenView = view;
    }
    if (!screenView)
    {
        cancelDrag();
        return;
    }

    ImGui::Begin("Transform Gizmo");
    ImGui::RadioButton("Translate", &m_gizmoOperation, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Rotate", &m_gizmoOperation, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Scale", &m_gizmoOperation, 2);
    ImGui::Checkbox("Local axes", &m_gizmoLocal);
    if (m_gizmoOperation == 2) ImGui::TextUnformatted("Scale uses local axes.");
    if (!editor::CanApplyGizmoTransform(*node))
    {
        ImGui::TextUnformatted("Cannot edit: missing transform or invalid parent transform.");
        ImGui::End();
        cancelDrag();
        return;
    }
    auto transform = node->GetGlobalTransform();
    for (int axis = 0; axis < 3; ++axis)
    {
        const float length = glm::length(glm::vec3(transform[axis]));
        if (!std::isfinite(length) || length < 0.000001f)
        {
            ImGui::TextUnformatted("Cannot edit: a transform axis is zero or invalid.");
            ImGui::End();
            cancelDrag();
            return;
        }
    }
    ImGui::End();

    const auto view = screenView->GetViewMatrix();
    const auto projection = screenView->GetProjectionMatrix();
    const auto clip = projection * view * transform[3];
    if ((!std::isfinite(clip.w) || !std::isfinite(clip.z) || clip.w <= 0.0f || clip.z < -clip.w) &&
        !ImGuizmo::IsUsing())
    {
        return;
    }

    const auto viewport = ImGui::GetMainViewport();
    if (viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f)
    {
        cancelDrag();
        return;
    }
    ImGuizmo::SetRect(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
    ImGuizmo::SetOrthographic(std::abs(projection[3][3] - 1.0f) < 0.0001f);
    const ImGuizmo::OPERATION operations[] = {
        ImGuizmo::TRANSLATE, ImGuizmo::ROTATE, ImGuizmo::SCALE
    };
    if (ImGuizmo::Manipulate(
            glm::value_ptr(view), glm::value_ptr(projection),
            operations[m_gizmoOperation], m_gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD,
            glm::value_ptr(transform)))
    {
        if (!editor::ApplyGizmoTransform(*node, transform))
        {
            LOG_WARNING(LogEditor, "Cannot apply transform gizmo: invalid transform or singular parent.");
        }
    }
}

void Editor::Clear()
{
    m_menu.reset();
    m_widgets.clear();
}

void Editor::UpdateWidgets()
{
    ZoneScopedN("Editor_UpdateWidgets");
    for (const auto& widget : m_widgets)
    {
        widget->Update();
    }
}

void Editor::DrawWidgets(RenderSystem& renderSystem) const
{
    ZoneScopedN("Editor_DrawWidgets");
    for (const auto& widget : m_widgets)
    {
        widget->Draw(renderSystem);
    }
}
