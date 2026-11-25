//
// Created by willbz on 2/1/26.
//

#pragma once
#include "SDL3/SDL_video.h"

namespace Flit {

    struct ISDLWindowService {
        virtual SDL_Window* GetRawWindow() = 0;
        virtual ~ISDLWindowService() = default;

        virtual bool SetRelativeMouseMode(bool enabled) = 0;
    };

}
