//
// Created by nutta on 7/28/2025.
//

#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/HashMap.h"

#include <SDL3/SDL.h>

#include "KeyInputMap.h"
#include "sigslot/signal.hpp"
#include "glm/glm.hpp"

NXS_NAMESPACE
{
    class InputManager final
    {
    public:
        InputManager();

        //! Update input states.
        void Update();
        void PostUpdate();

        void Cleanup();
        void ClearKeyStates();

        using KeyEventCallback = sigslot::signal<SDL_Keycode>;
        using MouseButtonEventCallback = sigslot::signal<int32_t, float, float>;
        using MouseMotionEventCallback = sigslot::signal<float, float>;

        void RegisterAxisInputMap(const std::string& actionName, const KeyInputMap& inputMap);
        NODISCARD glm::vec3 GetAxisValue(const std::string& actionName) const;

        void RegisterMouseAxisInputMap(const std::string& actionName, const MouseAxisMapping& inputMap);
        NODISCARD glm::vec2 GetMouseAxisValue(const std::string& actionName) const;

        void OnKeyDown(SDL_Keycode key);
        void OnKeyUp(SDL_Keycode key);

        void OnMouseDown(int32_t buttonId, float x, float y);
        void OnMouseUp(int32_t buttonId, float x, float y);
        void OnMouseMove(float x, float y);

        bool IsKeyPressed(SDL_Keycode key) const;
        bool IsMouseDown(int32_t buttonId) const;

        KeyEventCallback keyDownEventCallback;
        KeyEventCallback keyUpEventCallback;
        MouseButtonEventCallback mouseDownEventCallback;
        MouseButtonEventCallback mouseUpEventCallback;
        MouseMotionEventCallback mouseMotionEventCallback;

    private:
        struct MovieAxisMapValue
        {
            MouseAxisMapping mapping;
            glm::vec2 pos;
            glm::vec2 prevPos;
            bool recording;
        };
        // TODO: Record key states instead of pressing statuses.
        HashMap<SDL_Keycode, bool> m_keys;
        HashMap<int32_t, bool> m_mouseButtons;
        HashMap<std::string, KeyInputMap> m_axisInputMap;
        HashMap<std::string, MovieAxisMapValue> m_mouseAxisMappings;
    };
}
