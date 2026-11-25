#pragma once

#include <ranges>
#include <vector>
#include <memory>

#include "System.h"
#include "flit/core/context/FrameContext.h"

namespace Flit {

    class Runtime {
    public:
        Runtime() = default;
        Runtime(const Runtime&) = delete;
        Runtime& operator=(const Runtime&) = delete;

        template<typename T, typename... Args>
        T& AddSystem(Args&&... args) {
            static_assert(std::is_base_of_v<System, T>, "T must derive from Flit::System");

            auto system = std::make_unique<T>(std::forward<Args>(args)...);
            T& ref = *system;
            systems_.push_back(std::move(system));
            return ref;
        }

        System& AddSystem(std::unique_ptr<System> system) {
            System& ref = *system;
            systems_.push_back(std::move(system));
            return ref;
        }

        void Init() {
            if (initialized_) {
                return;
            }

            std::size_t initializedCount = 0;

            try {
                for (; initializedCount < systems_.size(); ++initializedCount) {
                    systems_[initializedCount]->Init(services_);
                }

                initialized_ = true;
            } catch (...) {
                while (initializedCount-- > 0) {
                    systems_[initializedCount]->Shutdown(services_);
                }
                throw;
            }
        }

        void PreUpdate(const FrameContext& ctx) {
            for (auto& system : systems_) {
                system->PreUpdate(ctx);
            }
        }

        void Update(const FrameContext& ctx) {
            for (auto& system : systems_) {
                system->Update(ctx);
            }
        }

        void PostUpdate(const FrameContext& ctx) {
            for (auto& system : systems_) {
                system->PostUpdate(ctx);
            }
        }

        void Tick(const FrameContext& ctx) {
            PreUpdate(ctx);
            Update(ctx);
            PostUpdate(ctx);
        }

        void Shutdown() {
            if (!initialized_) {
                systems_.clear();
                return;
            }

            for (auto & system : std::ranges::reverse_view(systems_)) {
                system->Shutdown(services_);
            }

            initialized_ = false;
            systems_.clear();
        }

        [[nodiscard]] ServiceRegistry& Services() { return services_; }
        [[nodiscard]] const ServiceRegistry& Services() const { return services_; }

    private:
        ServiceRegistry services_;
        std::vector<std::unique_ptr<System>> systems_;
        bool initialized_ = false;
    };
}
