//
// Created by willbz on 1/30/26.
//

#pragma once
#include <SDL3/SDL_events.h>
#include "flit/core/event/Event.h"

namespace Flit {
    class SDLInputEvent : public Event {
    public:
        SDL_Event event;

        explicit SDLInputEvent(SDL_Event event) : event(event) {}

        EVENT_CLASS_TYPE(SDLInputEvent)

        [[nodiscard]] std::string ToString() const override { return "SDLInputEvent"; }
    };
}