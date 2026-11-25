//
// Created by willbz on 1/29/26.
//
#pragma once
#include "Event.h"
#include <functional>
#include <memory>

namespace Flit {

    struct EventListenerToken {
        size_t id;
        EventTypeID type;
    };
    class IEventBus {
    public:
        virtual ~IEventBus() = default;

        template<typename T>
        EventListenerToken Subscribe(std::function<void(const T&)> callback) {
            auto wrapper = [func = std::move(callback)](const Event& e) {
                if (e.GetType() == T::GetStaticType()) {
                    func(static_cast<const T&>(e));
                }
            };
            return SubscribeInternal(T::GetStaticType(), wrapper);
        }

        virtual void Unsubscribe(EventListenerToken& token) = 0;
        virtual void Publish(Event& e) = 0;
        virtual void QueueEvent(std::unique_ptr<Event> e) = 0;

        template<typename T, typename... Args>
        void Queue(Args&&... args) {
            QueueEvent(std::make_unique<T>(std::forward<Args>(args)...));
        }

    protected:
        virtual EventListenerToken SubscribeInternal(EventTypeID type, std::function<void(const Event&)> callback) = 0;
    };
}