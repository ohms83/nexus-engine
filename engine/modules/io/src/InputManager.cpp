//
// Created by nutta on 7/28/2025.
//

#include "nexus/debug/LogDispatcher.h"
#include "nexus/io/InputManager.h"

#include <ranges>

USING_NAMESPACE_NXS;

DEFINE_LOG(InputManager);

#define VEC2_TO_STR(v) std::format("({}, {})", (v).x, (v).y)
#define VEC3_TO_STR(v) std::format("({}, {}, {})", (v).x, (v).y, (v).z)

InputManager::InputManager()
{
    DISABLE_LOG(LogInputManager);
}

void InputManager::Update()
{
}

void InputManager::PostUpdate()
{
    for (auto& mouseAxisMap : m_mouseAxisMappings | std::views::values)
    {
        if (!mouseAxisMap.recording) continue;
        mouseAxisMap.prevPos = mouseAxisMap.pos;
    }
}

void InputManager::Cleanup()
{
    keyDownEventCallback.disconnect_all();
    keyUpEventCallback.disconnect_all();
    mouseDownEventCallback.disconnect_all();
    mouseUpEventCallback.disconnect_all();
    mouseMotionEventCallback.disconnect_all();
    m_axisInputMap.clear();
    m_keys.clear();
    m_mouseButtons.clear();
    m_mouseAxisMappings.clear();
}

void InputManager::ClearKeyStates()
{
    m_keys.clear();
    for (auto& keyInputMap : m_axisInputMap | std::views::values)
    {
        keyInputMap.keyState = 0;
    }

    m_mouseButtons.clear();
    for (auto& mouseAxisMap : m_mouseAxisMappings | std::views::values)
    {
        mouseAxisMap.pos = mouseAxisMap.prevPos = {0, 0};
    }
}

void InputManager::RegisterAxisInputMap(const std::string& actionName, const KeyInputMap& inputMap)
{
    m_axisInputMap[actionName] = inputMap;
}

glm::vec3 InputManager::GetAxisValue(const std::string& actionName) const
{
    glm::vec3 axisValue{};
    if (const auto&  inputMap = m_axisInputMap.find(actionName); inputMap != m_axisInputMap.end())
    {
        const KeyInputMap& keyInputMap = inputMap->second;
        if (keyInputMap.keyState & KeyInputMap::AxisPlusX)  axisValue.x += 1.0f;
        if (keyInputMap.keyState & KeyInputMap::AxisMinusX) axisValue.x -= 1.0f;
        if (keyInputMap.keyState & KeyInputMap::AxisPlusY)  axisValue.y += 1.0f;
        if (keyInputMap.keyState & KeyInputMap::AxisMinusY) axisValue.y -= 1.0f;
        if (keyInputMap.keyState & KeyInputMap::AxisPlusZ)  axisValue.z += 1.0f;
        if (keyInputMap.keyState & KeyInputMap::AxisMinusZ) axisValue.z -= 1.0f;
    }
    return axisValue;
}

void InputManager::RegisterMouseAxisInputMap(const std::string& actionName, const MouseAxisMapping& inputMap)
{
    m_mouseAxisMappings[actionName] = { inputMap, glm::vec2{0, 0}, glm::vec2{0, 0}, false };
}

glm::vec2 InputManager::GetMouseAxisValue(const std::string& actionName) const
{
    if (const auto& itr = m_mouseAxisMappings.find(actionName); itr != m_mouseAxisMappings.end())
    {
        const MovieAxisMapValue& mouseAxisMap = itr->second;
        const auto diff = mouseAxisMap.prevPos - mouseAxisMap.pos;
        LOG_DEBUG(LogInputManager, std::format("actionName={} pos={} prevPos={} diff={}",
            actionName,
            VEC2_TO_STR(mouseAxisMap.pos),
            VEC2_TO_STR(mouseAxisMap.prevPos),
            VEC2_TO_STR(diff)));
        return mouseAxisMap.mapping.scale * diff;
    }
    return glm::vec2{0, 0};
}

void InputManager::OnKeyDown(const SDL_Keycode key)
{
    m_keys[key] = true;

    for (auto& keyAxisMap : m_axisInputMap | std::views::values)
    {
        keyAxisMap.OnKeyDown(key);
    }

    keyDownEventCallback(key);
    LOG_DEBUG(LogInputManager, std::format("OnKeyDown Key={}", key));
}

void InputManager::OnKeyUp(const SDL_Keycode key)
{
    m_keys[key] = false;

    for (auto& keyAxisMap : m_axisInputMap | std::views::values)
    {
        keyAxisMap.OnKeyUp(key);
    }

    keyUpEventCallback(key);
    LOG_DEBUG(LogInputManager, std::format("OnKeyUp Key={}", key));
}

void InputManager::OnMouseDown(const int32_t buttonId, const float x, const float y)
{
    m_mouseButtons[buttonId] = true;

    for (auto& mouseAxisMap : m_mouseAxisMappings | std::views::values)
    {
        if (mouseAxisMap.mapping.buttonIndex != buttonId) continue;

        mouseAxisMap.recording = mouseAxisMap.mapping.IsRecording(MouseRecordState::Down);
        if (mouseAxisMap.recording) {
            mouseAxisMap.pos = mouseAxisMap.prevPos = {x, y};
        }
        else {
            mouseAxisMap.pos = mouseAxisMap.prevPos = {0, 0};
        }
    }

    mouseDownEventCallback(buttonId, x, y);
    LOG_DEBUG(LogInputManager, std::format("OnMouseDown button={} x={} y={}", buttonId, x, y));
}

void InputManager::OnMouseUp(const int32_t buttonId, const float x, const float y)
{
    m_mouseButtons[buttonId] = false;

    for (auto& mouseAxisMap : m_mouseAxisMappings | std::views::values)
    {
        if (mouseAxisMap.mapping.buttonIndex != buttonId) continue;

        mouseAxisMap.recording = mouseAxisMap.mapping.IsRecording(MouseRecordState::Up);
        if (mouseAxisMap.recording) {
            mouseAxisMap.pos = mouseAxisMap.prevPos = {x, y};
        }
        else {
            mouseAxisMap.pos = mouseAxisMap.prevPos = {0, 0};
        }
    }

    mouseUpEventCallback(buttonId, x, y);
    LOG_DEBUG(LogInputManager, std::format("OnMouseUp button={} x={} y={}", buttonId, x, y));
}

void InputManager::OnMouseMove(const float x, const float y)
{
    LOG_DEBUG(LogInputManager, std::format("OnMouseMove x={} y={}", x, y));
    for (auto& mouseAxisMap : m_mouseAxisMappings | std::views::values)
    {
        if (!mouseAxisMap.recording) continue;

        mouseAxisMap.pos = {x, y};
        LOG_DEBUG(LogInputManager, std::format("OnMouseMove pos={} prevPos={}",
            VEC2_TO_STR(mouseAxisMap.pos),
            VEC2_TO_STR(mouseAxisMap.prevPos)));
    }
    mouseMotionEventCallback(x, y);
}

bool InputManager::IsKeyPressed(SDL_Keycode key) const
{
    if (m_keys.contains(key)) {
        return m_keys.at(key);
    }
    return false;
}

bool InputManager::IsMouseDown(const int32_t buttonId) const
{
    if (const auto& itr = m_mouseButtons.find(buttonId); itr != m_mouseButtons.end()) return itr->second;
    return false;
}
