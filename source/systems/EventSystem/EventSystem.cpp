//
// Created by willbz on 1/29/26.
//

#include "flit/systems/event/EventSystem.h"

std::unique_ptr<Flit::System> CreateEventModule() {
    return std::make_unique<Flit::EventSystem>();
}