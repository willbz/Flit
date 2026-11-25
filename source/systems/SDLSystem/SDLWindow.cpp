#include "flit/systems/sdl/SDLWindow.h"
#include "flit/core/logging/Logger.h"
#include <format>

SDLWindowWrapper::SDLWindowWrapper(const char* title, int w, int h, SDL_WindowFlags flags) {
	m_window = SDL_CreateWindow(title, w, h, flags);
	if (!m_window) {
		Flit::LogError(std::format("SDL_CreateWindow failed: {}", SDL_GetError()));
	} else {
		Flit::LogInfo("SDL window created successfully.");
	}
}

SDLWindowWrapper::~SDLWindowWrapper() {
	if (m_window) {
		SDL_DestroyWindow(m_window);
		m_window = nullptr;
	}
}