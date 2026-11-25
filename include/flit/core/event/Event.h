//
// Created by willbz on 1/29/26.
//
#pragma once
#include <cstdint>
#include <string>

namespace Flit {

    using EventTypeID = std::uint64_t;

    constexpr EventTypeID HashEventName(std::string_view name) {
        EventTypeID hash = 14695981039346656037ull;
        for (const char c : name) {
            hash ^= static_cast<unsigned char>(c);
            hash *= 1099511628211ull;
        }
        return hash;
    }

    class Event {
    public:
        virtual ~Event() = default;
        [[nodiscard]] virtual EventTypeID GetType() const = 0;
        [[nodiscard]] virtual const char* GetName() const = 0;
        [[nodiscard]] virtual std::string ToString() const { return GetName(); };

        bool Handled = false;
    };

    #define EVENT_CLASS_TYPE(type) \
        static EventTypeID GetStaticType() { return ::Flit::HashEventName(#type); } \
        virtual EventTypeID GetType() const override { return GetStaticType(); } \
        virtual const char* GetName() const override { return #type; }
}