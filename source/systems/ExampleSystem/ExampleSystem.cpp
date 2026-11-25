// ExampleModule.cpp
//
// Example module for FlitWork
//
// Output Format Example:
// Loaded!
// Updating... dt=0.0167
//
// Author: William Zweifel
// Last Update: 2026-01-29

#include "../../core/system/Runtime.h"
#include "core/logging/Logger.h"   // Logging system

#include <format>

namespace {

    struct ExampleSystem : Flit::System {
        [[nodiscard]] std::string_view Name() const override { return "Example"; }

        void Init(Flit::ServiceRegistry& services) override {
            Flit::LogInfo("Example Module initialized!");
        }

        void Shutdown(Flit::ServiceRegistry& services) override {
            Flit::LogInfo("Example Module cleaned up!");
        }

        void Update(const Flit::FrameContext& ctx) override {
            Flit::LogTrace(std::format("Updating... dt={:.4f}", ctx.dt));
        }
    };

    std::unique_ptr<Flit::System> CreateExampleModule() {
        return std::make_unique<ExampleSystem>();
    }

}