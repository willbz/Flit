// An initial impl of SDL for use in rendering

#include <format>

#include "flit/core/system/Runtime.h"
#include "flit/core/logging/Logger.h"

#include "flit/systems/sdl/SDLSystem.h"

#include <thread>
#include <SDL3/SDL_init.h>

#include "flit/systems/sdl/SDLInputEvent.h"
#include "flit/core/event/IEventBus.h"
#include "flit/core/event/KeyEvent.h"
#include "flit/core/event/MouseEvent.h"
#include "flit/core/event/WindowEvent.h"
#include "flit/core/services/ServiceRegistry.h"
#include "flit/core/system/System.h"
#include "flit/systems/sdl/ISDLWindowService.h"
#include "flit/systems/sdl/SDLWindow.h"

[[nodiscard]] Flit::KeyCode toFlitKey(const SDL_Keycode key) {
	switch (key) {
		case SDLK_W: return Flit::KeyCode::W;
		case SDLK_A: return Flit::KeyCode::A;
		case SDLK_S: return Flit::KeyCode::S;
		case SDLK_D: return Flit::KeyCode::D;
		case SDLK_F: return Flit::KeyCode::F;

		case SDLK_UP: return Flit::KeyCode::Up;
		case SDLK_DOWN: return Flit::KeyCode::Down;
		case SDLK_LEFT: return Flit::KeyCode::Left;
		case SDLK_RIGHT: return Flit::KeyCode::Right;

		case SDLK_SPACE: return Flit::KeyCode::Space;
		case SDLK_ESCAPE: return Flit::KeyCode::Escape;

		default: return Flit::KeyCode::Unknown;
	}
}

void SDLSystem::Init(Flit::ServiceRegistry &services) {
	const bool ok = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
	if (!ok) {
		const char* err = SDL_GetError();
		throw std::runtime_error(
			std::format("SDL_Init failed: {}", err ? err : "Unknown Error")
		);
	}

	constexpr SDL_WindowFlags windowFlags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;

	window_ = CreateSDLWindow("Flit Engine",1280, 720, windowFlags);
	if (!window_ || !window_->getHandle()) {
		const char* sdlError = SDL_GetError();
		const std::string errorMessage =
			sdlError ? sdlError : "Unknown SDL error";

		window_.reset();
		SDL_Quit();

		throw std::runtime_error(std::format(
			"Failed to create SDL window: {}",
			errorMessage
		));
	}

	eventBus_ = &services.Require<Flit::IEventBus>();
	services.Register<ISDLWindowService>(this);

	const int runtimeVersion = SDL_GetVersion();

	Flit::LogInfo(std::format(
		"SDL compile version={}.{}.{}, runtime version={}.{}.{}, videoDriver='{}'",
		SDL_MAJOR_VERSION,
		SDL_MINOR_VERSION,
		SDL_MICRO_VERSION,
		SDL_VERSIONNUM_MAJOR(runtimeVersion),
		SDL_VERSIONNUM_MINOR(runtimeVersion),
		SDL_VERSIONNUM_MICRO(runtimeVersion),
		SDL_GetCurrentVideoDriver()
			? SDL_GetCurrentVideoDriver()
			: "unknown"
	));

	Flit::LogInfo("SDL Initialized");
}

void SDLSystem::Shutdown(Flit::ServiceRegistry& services) {
	services.Unregister<ISDLWindowService>();
	eventBus_ = nullptr;
	window_.reset();
	SDL_Quit();

	Flit::LogInfo("SDL Shutdown");
}

SDL_Window* SDLSystem::GetRawWindow() {
	return window_ ? window_->getHandle() : nullptr;
}

bool SDLSystem::SetRelativeMouseMode(const bool enabled) {
	relativeMouseModeRequested_ = enabled;
	return ApplyRelativeMouseMode();
}

bool SDLSystem::ApplyRelativeMouseMode() {
	SDL_Window* window = GetRawWindow();
	if (!window) {
		Flit::LogError("Cannot change relative mouse mode: SDL window is not initalized!");
		return false;
	}

	SDL_ClearError();
	const bool succeeded = SDL_SetWindowRelativeMouseMode(
		window,
		relativeMouseModeRequested_
	);
	const bool active = SDL_GetWindowRelativeMouseMode(window);

	return succeeded && active == relativeMouseModeRequested_;
}

void SDLSystem::PreUpdate(const Flit::FrameContext &ctx) {
	(void)ctx;

	std::size_t eventCount = 0;
	SDL_Event e{};

	while (SDL_PollEvent(&e)) {
		++eventCount;


		if (eventBus_) {
			eventBus_->Queue<Flit::SDLInputEvent>(e);

			switch (e.type) {
				case SDL_EVENT_QUIT:
					eventBus_->Queue<Flit::WindowCloseEvent>();
					break;

				case SDL_EVENT_WINDOW_RESIZED:
					eventBus_->Queue<Flit::WindowResizeEvent>(e.window.data1, e.window.data2);
					break;

				case SDL_EVENT_WINDOW_MINIMIZED:
					eventBus_->Queue<Flit::WindowMinimizedEvent>();
					break;

				case SDL_EVENT_WINDOW_RESTORED:
					eventBus_->Queue<Flit::WindowRestoredEvent>();
					break;

				case SDL_EVENT_WINDOW_FOCUS_GAINED:
					if (relativeMouseModeRequested_) {
						ApplyRelativeMouseMode();
					}
					break;

				case SDL_EVENT_WINDOW_FOCUS_LOST:
					break;

				case SDL_EVENT_MOUSE_BUTTON_DOWN: {
					if (relativeMouseModeRequested_ &&
						!SDL_GetWindowRelativeMouseMode(GetRawWindow())) {
						ApplyRelativeMouseMode();
						}

					auto button = Flit::MouseButton::Unknown;
					switch (e.button.button) {
						case SDL_BUTTON_LEFT:
							button = Flit::MouseButton::Left;
							break;
						case SDL_BUTTON_RIGHT:
							button = Flit::MouseButton::Right;
							break;
						case SDL_BUTTON_MIDDLE:
							button = Flit::MouseButton::Middle;
							break;
						case SDL_BUTTON_X1:
							button = Flit::MouseButton::Back;
							break;
						case SDL_BUTTON_X2:
							button = Flit::MouseButton::Forward;
							break;
						default:
							break;
					}

					eventBus_->Queue<Flit::MouseClickedEvent>(
						e.button.x,
						e.button.y,
						button
					);
					break;
				}

				case SDL_EVENT_KEY_DOWN: {
					const Flit::KeyCode key = toFlitKey(e.key.key);
					if (key != Flit::KeyCode::Unknown) {
						eventBus_->Queue<Flit::KeyPressedEvent>(key, e.key.repeat);
					}
					break;
				}

				case SDL_EVENT_KEY_UP: {
					const Flit::KeyCode key = toFlitKey(e.key.key);
					if (key != Flit::KeyCode::Unknown) {
						eventBus_->Queue<Flit::KeyReleasedEvent>(key);
					}
					break;
				}

				case SDL_EVENT_MOUSE_MOTION: {
					eventBus_->Queue<Flit::MouseMovedEvent>(
						e.motion.xrel,
						e.motion.yrel
					);
					break;
				}

				default:
					break;
			}
		}
	}
}

std::unique_ptr<Flit::System> CreateSDLSystem(/* const EngineConfig& config */) {
	return std::make_unique<SDLSystem>(/* config */);
}

std::unique_ptr<SDLWindowWrapper> CreateSDLWindow(
	const char* title,
	int w, int h,
	SDL_WindowFlags flags
) {
	return std::make_unique<SDLWindowWrapper>(title, w, h, flags);
}