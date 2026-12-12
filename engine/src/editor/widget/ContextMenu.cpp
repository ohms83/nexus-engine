#include "editor/widget/ContextMenu.h"

#include "imgui.h"

USING_NAMESPACE_NXS;

static void DrawItems(const Array<ContextMenu::Item>& items, VariantData& data)
{
    for (const auto& item : items)
    {
        if (!item.children.empty())
        {
            if (ImGui::BeginMenu(item.name.c_str()))
            {
                DrawItems(item.children, data);
                ImGui::EndMenu();
            }
        }
        else if (ImGui::MenuItem(item.name.c_str()))
        {
            if (item.handler) item.handler(item.name, data);
        }
    }
}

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
        DrawItems(items, data);
        ImGui::EndPopup();
    }
    if (!ImGui::IsPopupOpen(menuId)) {
        Close();
    }
}
