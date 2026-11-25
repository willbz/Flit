//
// Created by willbz on 1/30/26.
//

#pragma once
#include <functional>

namespace Flit {

    class IImGuiService {
    public:
        virtual ~IImGuiService() = default;

        virtual void Submit(std::function<void()>&& uiFunc) = 0;
    };
}