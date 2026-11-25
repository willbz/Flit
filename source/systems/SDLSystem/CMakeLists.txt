find_package(SDL3 CONFIG REQUIRED)

add_library(SDLSystem STATIC
	SDLSystem.cpp
	SDLWindow.cpp
)

add_library(Flit::SDL ALIAS SDLSystem)

set_target_properties(SDLSystem PROPERTIES
		EXPORT_NAME SDL
)

target_link_libraries(SDLSystem PUBLIC
		Flit::Core
		SDL3::SDL3
)

target_include_directories(SDLSystem PUBLIC
		$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
		$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(
		TARGETS SDLSystem
		EXPORT FlitTargets
		ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
		LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
		RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
		INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)