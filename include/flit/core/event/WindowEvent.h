//
// Created by willbz on 1/29/26.
//

#pragma once
#include "Event.h"
#include <sstream>

namespace Flit {

    class WindowCloseEvent : public Event {
    public:
        EVENT_CLASS_TYPE(WindowCloseEvent)
    };

    class WindowResizeEvent : public Event {
    public:
        WindowResizeEvent(unsigned width, unsigned int height)
            : width_(width), height_(height) {}

        [[nodiscard]] unsigned int GetWidth() const { return width_; }
        [[nodiscard]] unsigned int GetHeight() const { return height_; }

        [[nodiscard]] std::string ToString() const override {
            std::stringstream ss;
            ss << "WindowResizeEvent: " << width_ << ", " << height_;
            return ss.str();
        }

        EVENT_CLASS_TYPE(WindowResizeEvent)

    private:
        unsigned int width_, height_;
    };

    class WindowMinimizedEvent : public Event {
    public:
        EVENT_CLASS_TYPE(WindowMinimizedEvent)
    };

    class WindowRestoredEvent : public Event {
    public:
        EVENT_CLASS_TYPE(WindowRestoredEvent)
    };
}