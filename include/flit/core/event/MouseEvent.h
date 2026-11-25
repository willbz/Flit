//
// Created by willbz on 8/30/26.
//
#pragma once

#include "Event.h"

namespace Flit {

    enum class MouseButton {
        Unknown,
        Left,
        Right,
        Middle,
        Back,
        Forward
    };

    class MouseClickedEvent : public Event {
    public:
        MouseClickedEvent(float x, float y, MouseButton button)
            : x_(x), y_(y), button_(button) {
        }

        [[nodiscard]] float GetX() const { return x_; }
        [[nodiscard]] float GetY() const { return y_; }
        [[nodiscard]] MouseButton GetButton() const { return button_; }

        EVENT_CLASS_TYPE(MouseClickedEvent)

    private:
        float x_, y_;
        MouseButton button_;
    };

    class MouseMovedEvent : public Event {
    public:
        MouseMovedEvent(float deltaX, float deltaY)
            : deltaX_(deltaX), deltaY_(deltaY) {
        }

        [[nodiscard]] float GetDeltaX() const { return deltaX_; }
        [[nodiscard]] float GetDeltaY() const { return deltaY_; }

        EVENT_CLASS_TYPE(MouseMovedEvent)

    private:
        float deltaX_ = 0.0f;
        float deltaY_ = 0.0f;
    };
}
