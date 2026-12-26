//
// Created by nutta on 7/29/2025.
//

#pragma once

#include "nexus/NxsDefine.h"
#include "nexus/container/HashMap.h"
#include "glm/glm.hpp"

#include <initializer_list>

#include <SDL3/SDL.h>

NXS_NAMESPACE
{
    struct KeyInputMap
    {
        HashMap<SDL_Keycode, int32_t> keyAxisMap;
        int32_t keyState = 0;

        KeyInputMap() = default;
        KeyInputMap(std::initializer_list<HashMap<SDL_Keycode, int32_t>::value_type> init)
            : keyAxisMap(init)
        {}

        void OnKeyDown(SDL_Keycode key);
        void OnKeyUp(SDL_Keycode key);

        static constexpr int32_t AxisPlusX  = 0x01;
        static constexpr int32_t AxisMinusX = 0x02;
        static constexpr int32_t AxisPlusY  = 0x04;
        static constexpr int32_t AxisMinusY = 0x08;
        static constexpr int32_t AxisPlusZ  = 0x10;
        static constexpr int32_t AxisMinusZ = 0x20;
    };

    enum class MouseRecordState : uint8_t
    {
        Down    = 0x01,
        Up      = 0x02,
        Always  = 0xFF,
    };

    struct MouseAxisMapping
    {
        /**
         * Identify the state of the mouse button that this input will be registered.
         */
        MouseRecordState recState = MouseRecordState::Always;
        /**
         * Must be one of the following values:
         * - SDL_BUTTON_LEFT
         * - SDL_BUTTON_MIDDLE
         * - SDL_BUTTON_RIGHT
         * - SDL_BUTTON_X1
         * - SDL_BUTTON_X2
         *
         * Note: If @c down is false, this parameter will be ignored.
         */
        int32_t buttonIndex = 0;
        //! Input scaling (sensitivity).
        glm::vec2 scale {1, 1};

        /**
         * @brief Check whether 
         * 
         * @param state 
         * @return true 
         * @return false 
         */
        inline bool IsRecording(MouseRecordState state)
        {
            return INT_CAST(recState) & INT_CAST(state);
        }
    };
}
