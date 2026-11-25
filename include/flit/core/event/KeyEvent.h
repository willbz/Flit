//
// Created by willbz on 4/8/26.
//
#pragma once

#include "Event.h"

namespace Flit {

    enum class KeyCode {
        Unknown = 0,

        A, B, C, D, E, F, G, H, I, J, K, L, M,
        N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

        Num0, Num1, Num2, Num3, Num4,
        Num5, Num6, Num7, Num8, Num9,

        Up,
        Down,
        Left,
        Right,

        Space,
        Escape,
        Enter,
        Tab,
        Backspace,

        LeftShift,
        RightShift,
        LeftCtrl,
        RightCtrl,
        LeftAlt,
        RightAlt,
    };

    class KeyPressedEvent : public Event {
    public:
        explicit KeyPressedEvent(KeyCode key, bool repeated = false)
            : key_(key), repeated_(repeated) {
        }

        [[nodiscard]] KeyCode GetKey() const { return key_; }
        [[nodiscard]] bool IsRepeated() const { return repeated_; }

        EVENT_CLASS_TYPE(KeyPressedEvent)

    private:
        KeyCode key_ = KeyCode::Unknown;
        bool repeated_ = false;
    };

    class KeyReleasedEvent : public Event {
    public:
        explicit KeyReleasedEvent(KeyCode key)
            : key_(key) {
        }

        [[nodiscard]] KeyCode GetKey() const { return key_; }

        EVENT_CLASS_TYPE(KeyReleasedEvent)

    private:
        KeyCode key_ = KeyCode::Unknown;
    };
}
