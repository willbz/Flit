#pragma once
#include <SDL3/SDL.h>

class SDLWindowWrapper {
public:
	SDLWindowWrapper(const char* title, int w, int h, SDL_WindowFlags flags);
	~SDLWindowWrapper();

	SDL_Window* getHandle() const { return m_window; }

private:
	SDL_Window* m_window = nullptr;
};