//
// Created by willbz on 1/29/26.
//
#pragma once
#include "flit/core/context/FrameContext.h"
#include "flit/core/services/ServiceRegistry.h"

namespace Flit {

    class System {
    public:
        virtual ~System() = default;

        [[nodiscard]] virtual std::string_view Name() const = 0;

        virtual void Init(ServiceRegistry& services) = 0;
        virtual void Shutdown(ServiceRegistry& services) = 0;

        virtual void PreUpdate(const FrameContext& ctx) {}
        virtual void Update(const FrameContext& ctx) {}
        virtual void PostUpdate(const FrameContext& ctx) {}
    };
}
