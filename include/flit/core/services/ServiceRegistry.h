//
// Created by willbz on 1/29/26.
//
#pragma once
#include <format>
#include <stdexcept>
#include <typeindex>
#include <unordered_map>

namespace Flit {

    class ServiceRegistry {
    public:
        template<typename T>
        void Register(T* service) {
            services_[std::type_index(typeid(T))] = service;
        }

        template<typename T>
        void Unregister() {
            services_.erase(std::type_index(typeid(T)));
        }

        template<typename T>
        [[nodiscard]] T* Get() {
            if (const auto it = services_.find(std::type_index(typeid(T))); it != services_.end()) {
                return static_cast<T*>(it->second);
            }
            return nullptr;
        }

        template<typename T>
        [[nodiscard]] T& Require() {
            if (T* service = Get<T>()) {
                return *service;
            }
            throw std::runtime_error(
                std::format("Required service '{}' not found", typeid(T).name())
            );
        }

        template<typename T>
        [[nodiscard]] const T& Require() const {
            if (T* service = Get<T>()) {
                return *service;
            }
            throw std::runtime_error(
                std::format("Required service '{}' not found", typeid(T).name())
            );
        }

        bool Has(std::type_index type) const { return services_.contains(type); }

        template<typename T>
        [[nodiscard]] bool Has() const { return services_.contains(std::type_index(typeid(T))); }

    private:
        std::unordered_map<std::type_index, void*> services_;
    };
}
