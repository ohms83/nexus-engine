#pragma once

#include <cstdint>

#include "nexus/NxsDefine.h"
#include "SDL3/SDL_keycode.h"

NXS_NAMESPACE
{
    // Values match SDL_Keycode so they can be cast directly from SDL events.
    enum class KeyCode : uint32_t
    {
        None            = SDLK_UNKNOWN,
        Return          = SDLK_RETURN,
        Escape          = SDLK_ESCAPE,
        BackSpace       = SDLK_BACKSPACE,
        Tab             = SDLK_TAB,
        Space           = SDLK_SPACE,
        Exclaim         = SDLK_EXCLAIM,
        DoubleQuote     = SDLK_DBLAPOSTROPHE,
        Hash            = SDLK_HASH,
        Dollar          = SDLK_DOLLAR,
        Percent         = SDLK_PERCENT,
        Ampersand       = SDLK_AMPERSAND,
        Apostrophe      = SDLK_APOSTROPHE,
        LeftParen       = SDLK_LEFTPAREN,
        RightParen      = SDLK_RIGHTPAREN,
        Asterisk        = SDLK_ASTERISK,
        Plus            = SDLK_PLUS,
        Comma           = SDLK_COMMA,
        Minus           = SDLK_MINUS,
        Period          = SDLK_PERIOD,
        Slash           = SDLK_SLASH,

        Num0            = SDLK_0,
        Num1            = SDLK_1,
        Num2            = SDLK_2,
        Num3            = SDLK_3,
        Num4            = SDLK_4,
        Num5            = SDLK_5,
        Num6            = SDLK_6,
        Num7            = SDLK_7,
        Num8            = SDLK_8,
        Num9            = SDLK_9,

        Colon           = SDLK_COLON,
        Semicolon       = SDLK_SEMICOLON,
        Less            = SDLK_LESS,
        Equals          = SDLK_EQUALS,
        Greater         = SDLK_GREATER,
        Question        = SDLK_QUESTION,
        At              = SDLK_AT,
        LeftBracket     = SDLK_LEFTBRACKET,
        Backslash       = SDLK_BACKSLASH,
        RightBracket    = SDLK_RIGHTBRACKET,
        Caret           = SDLK_CARET,
        Underscore      = SDLK_UNDERSCORE,
        Grave           = SDLK_GRAVE,

        A = SDLK_A, B = SDLK_B, C = SDLK_C, D = SDLK_D, E = SDLK_E, F = SDLK_F, G = SDLK_G,
        H = SDLK_H, I = SDLK_I, J = SDLK_J, K = SDLK_K, L = SDLK_L, M = SDLK_M, N = SDLK_N,
        O = SDLK_O, P = SDLK_P, Q = SDLK_Q, R = SDLK_R, S = SDLK_S, T = SDLK_T, U = SDLK_U,
        V = SDLK_V, W = SDLK_W, X = SDLK_X, Y = SDLK_Y, Z = SDLK_Z,

        Delete          = SDLK_DELETE,
        CapsLock        = SDLK_CAPSLOCK,

        F1 = SDLK_F1, F2 = SDLK_F2, F3 = SDLK_F3, F4 = SDLK_F4, F5 = SDLK_F5, F6 = SDLK_F6,
        F7 = SDLK_F7, F8 = SDLK_F8, F9 = SDLK_F9, F10 = SDLK_F10, F11 = SDLK_F11, F12 = SDLK_F12,

        PrintScreen     = SDLK_PRINTSCREEN,
        ScrollLock      = SDLK_SCROLLLOCK,
        Pause           = SDLK_PAUSE,
        Insert          = SDLK_INSERT,
        Home            = SDLK_HOME,
        PageUp          = SDLK_PAGEUP,
        End             = SDLK_END,
        PageDown        = SDLK_PAGEDOWN,
        Right           = SDLK_RIGHT,
        Left            = SDLK_LEFT,
        Down            = SDLK_DOWN,
        Up              = SDLK_UP,

        NumLock         = SDLK_NUMLOCKCLEAR,
        KpDivide        = SDLK_KP_DIVIDE,
        KpMultiply      = SDLK_KP_MULTIPLY,
        KpMinus         = SDLK_KP_MINUS,
        KpPlus          = SDLK_KP_PLUS,
        KpEnter         = SDLK_KP_ENTER,
        Kp1 = SDLK_KP_1, Kp2 = SDLK_KP_2, Kp3 = SDLK_KP_3, Kp4 = SDLK_KP_4, Kp5 = SDLK_KP_5,
        Kp6 = SDLK_KP_6, Kp7 = SDLK_KP_7, Kp8 = SDLK_KP_8, Kp9 = SDLK_KP_9, Kp0 = SDLK_KP_0,
        KpPeriod        = SDLK_KP_PERIOD,
        KpEquals        = SDLK_KP_EQUALS,

        Application     = SDLK_APPLICATION,
        Menu            = SDLK_MENU,

        F13 = SDLK_F13, F14 = SDLK_F14, F15 = SDLK_F15, F16 = SDLK_F16, F17 = SDLK_F17, F18 = SDLK_F18,
        F19 = SDLK_F19, F20 = SDLK_F20, F21 = SDLK_F21, F22 = SDLK_F22, F23 = SDLK_F23, F24 = SDLK_F24,

        Undo            = SDLK_UNDO,
        Cut             = SDLK_CUT,
        Copy            = SDLK_COPY,
        Paste           = SDLK_PASTE,
        Find            = SDLK_FIND,
        Mute            = SDLK_MUTE,
        VolumeUp        = SDLK_VOLUMEUP,
        VolumeDown      = SDLK_VOLUMEDOWN,

        LeftCtrl        = SDLK_LCTRL,
        LeftShift       = SDLK_LSHIFT,
        LeftAlt         = SDLK_LALT,
        LeftGui         = SDLK_LGUI,
        RightCtrl       = SDLK_RCTRL,
        RightShift      = SDLK_RSHIFT,
        RightAlt        = SDLK_RALT,
        RightGui        = SDLK_RGUI,

        MediaPlay       = SDLK_MEDIA_PLAY,
        MediaPause      = SDLK_MEDIA_PAUSE,
        MediaNext       = SDLK_MEDIA_NEXT_TRACK,
        MediaPrevious   = SDLK_MEDIA_PREVIOUS_TRACK,
        MediaStop       = SDLK_MEDIA_STOP,
        MediaPlayPause  = SDLK_MEDIA_PLAY_PAUSE,
    };
}
