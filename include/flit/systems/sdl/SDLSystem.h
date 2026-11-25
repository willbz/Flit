#pragma once

#include <memory>
#include <thread>

#include "flit/systems/sdl/SDLWindow.h"
#include "flit/core/event/IEventBus.h"
#include "flit/core/event/KeyEvent.h"
#include "ISDLWindowService.h"
#include "flit/core/system/System.h"

class SDLSystem final : public Flit::System, public Flit::ISDLWindowService {
public:
     [[nodiscard]] std::string_view Name() const override { return "SDL"; }

     void Init(Flit::ServiceRegistry& services) override;
     void Shutdown(Flit::ServiceRegistry& services) override;
     void PreUpdate(const Flit::FrameContext& ctx) override;

     [[nodiscard]] SDL_Window* GetRawWindow() override;
     bool SetRelativeMouseMode(bool enabled) override;

private:
     bool ApplyRelativeMouseMode();
     bool relativeMouseModeRequested_ = false;

     std::unique_ptr<SDLWindowWrapper> window_;
     Flit::IEventBus* eventBus_ = nullptr;
};


std::unique_ptr<Flit::System> CreateSDLSystem();

std::unique_ptr<SDLWindowWrapper> CreateSDLWindow(
     const char* title,
     int w, int h,
     SDL_WindowFlags flags
);

[[nodiscard]] Flit::KeyCode toFlitKey(SDL_Keycode key);