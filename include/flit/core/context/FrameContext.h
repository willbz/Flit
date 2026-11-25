//
// Created by willbz on 1/29/26.
//

#pragma once
#include <cstdint>

namespace Flit {

    struct FrameContext {
        float dt = 0.0f;
        std::uint64_t frameIndex = 0;
    };

}