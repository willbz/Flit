cmake_minimum_required(VERSION 3.20)
project(Flit VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(FLIT_BUILD_COLLISION "Build collision utilities" ON)
option(FLIT_BUILD_IMAGE "Build image utilities" ON)
option(FLIT_BUILD_EVENT_SYSTEM "Build the event system" ON)
option(FLIT_BUILD_SDL_SYSTEM "Build the SDL system" ON)
option(FLIT_BUILD_AUDIO_SYSTEM "Build the audio system" ON)
option(FLIT_BUILD_IMGUI_SYSTEM "Build the ImGui system" ON)
option(FLIT_BUILD_VULKAN_SYSTEM "Build the Vulkan system" ON)
option(FLIT_BUILD_EXAMPLES "Build Flit examples" OFF)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/FlitDependencies.cmake")

add_subdirectory(source/core)
add_subdirectory(source/utilities)

if(FLIT_BUILD_EVENT_SYSTEM)
    add_subdirectory(source/systems/EventSystem)
endif()

if(FLIT_BUILD_SDL_SYSTEM)
    add_subdirectory(source/systems/SDLSystem)
endif()

if(FLIT_BUILD_AUDIO_SYSTEM)
    add_subdirectory(source/systems/AudioSystem)
endif()

if(FLIT_BUILD_VULKAN_SYSTEM)
    if(NOT FLIT_BUILD_SDL_SYSTEM)
        message(FATAL_ERROR
                "FLIT_BUILD_VULKAN_SYSTEM currently requires FLIT_BUILD_SDL_SYSTEM"
        )
    endif()

    add_subdirectory(source/systems/VulkanSystem)
endif()

if(FLIT_BUILD_IMGUI_SYSTEM)
    if(NOT FLIT_BUILD_SDL_SYSTEM)
        message(FATAL_ERROR
                "FLIT_BUILD_IMGUI_SYSTEM currently requires FLIT_BUILD_SDL_SYSTEM"
        )
    endif()

    add_subdirectory(source/integrations/ImGuiVulkan)
endif()

if(FLIT_BUILD_EXAMPLES)
    add_subdirectory(source/systems/ExampleSystem)
endif()


configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/FlitConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/FlitConfig.cmake"
        INSTALL_DESTINATION
            "${CMAKE_INSTALL_LIBDIR}/cmake/Flit"
)

write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/FlitConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMajorVersion
)

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/FlitConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/FlitConfigVersion.cmake"
    DESTINATION
        "${CMAKE_INSTALL_LIBDIR}/cmake/Flit"
)

install(
      DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
      DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)

install(
    EXPORT FlitTargets
    FILE FlitTargets.cmake
    NAMESPACE Flit::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Flit"
)