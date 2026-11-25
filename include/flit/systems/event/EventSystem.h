//
// Created by willbz on 1/29/26.
//

#pragma once

#include <memory>
#include <queue>

#include "flit/core/event/IEventBus.h"
#include "flit/core/system/System.h"

std::unique_ptr<Flit::System> CreateEventModule();

namespace Flit {
    class EventSystem : public System, public IEventBus {
    public:
        std::string_view Name() const override { return "EventModule"; }

        void Init(ServiceRegistry& services) override {
            services.Register<IEventBus>(this);
        }

        void Shutdown(ServiceRegistry& services) override {
            services.Unregister<IEventBus>();
            listeners_.clear();
            eventQueue_ = {};
        }

        void Update(const FrameContext& ctx) override {
            ProcessQueue();
        }

        // IEventBus Implementation

        void Publish(Event &e) override {
            auto it = listeners_.find(e.GetType());
            if (it != listeners_.end()) {
                for (auto& listener : it->second) {
                    listener.callback(e);
                    if (e.Handled) break;
                }
            }
        }

        void QueueEvent(std::unique_ptr<Event> e) override {
            eventQueue_.push(std::move(e));
        }

        void Unsubscribe(EventListenerToken& token) override {
            auto it = listeners_.find(token.type);
            if (it != listeners_.end()) {
                std::erase_if(it->second, [&](const ListenerEntry& entry) {
                    return entry.id == token.id;
                });
            }
        }

    protected:
        EventListenerToken SubscribeInternal(EventTypeID type, std::function<void(const Event&)> callback) override {
            size_t id = nextListenerId_++;
            listeners_[type].push_back({id, callback});
            return {id, type};
        }

    private:
        void ProcessQueue() {
            while (!eventQueue_.empty()) {
                auto& e = eventQueue_.front();
                Publish(*e);
                eventQueue_.pop();
            }
        }

        struct ListenerEntry {
            size_t id;
            std::function<void(const Event&)> callback;
        };

        size_t nextListenerId_ = 0;
        std::unordered_map<EventTypeID, std::vector<ListenerEntry>> listeners_;
        std::queue<std::unique_ptr<Event>> eventQueue_;
    };
}