include_guard(GLOBAL)

find_package(glm CONFIG REQUIRED)

if (NOT TARGET glm::glm)
    message(FATAL_ERROR
        "GLM was found, but the expected glm::glm target is unavailable"
    )
endif()

if(FLIT_BUILD_SDL_SYSTEM)
    find_package(SDL3 CONFIG REQUIRED)

    if(NOT TARGET SDL3::SDL3)
        message(FATAL_ERROR
                "SDL3 was found, but SDL3::SDL3 is unavailable"
        )
    endif()
endif()

if(FLIT_BUILD_IMAGE)
    find_path(
            STB_INCLUDE_DIR
            NAMES stb_image.h
            REQUIRED
    )

    if(NOT TARGET stb::stb)
        add_library(stb::stb INTERFACE IMPORTED GLOBAL)

        set_target_properties(stb::stb PROPERTIES
                INTERFACE_INCLUDE_DIRECTORIES "${STB_INCLUDE_DIR}"
        )
    endif()
endif()

if(FLIT_BUILD_AUDIO_SYSTEM)
    find_path(
            MINIAUDIO_INCLUDE_DIR
            NAMES miniaudio.h
            REQUIRED
    )

    if(NOT TARGET miniaudio::miniaudio)
        add_library(miniaudio::miniaudio INTERFACE IMPORTED GLOBAL)

        set_target_properties(miniaudio::miniaudio PROPERTIES
                INTERFACE_INCLUDE_DIRECTORIES "${MINIAUDIO_INCLUDE_DIR}"
        )
    endif()
endif()

if(FLIT_BUILD_IMGUI_SYSTEM)
    find_package(imgui CONFIG REQUIRED)

    if(NOT TARGET imgui::imgui)
        message(FATAL_ERROR
                "ImGui was found, but imgui::imgui is unavailable"
        )
    endif()
endif()

if(FLIT_BUILD_VULKAN_SYSTEM)
    find_package(Vulkan REQUIRED)
    find_package(fastgltf CONFIG REQUIRED)
    find_package(VulkanMemoryAllocator CONFIG REQUIRED)
    find_package(vk-bootstrap CONFIG REQUIRED)
endif()