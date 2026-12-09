add_library(VulkanSystem STATIC
	vk_initializers.cpp
	vk_images.cpp
	vk_pipelines.cpp
	vk_descriptors.cpp
	vk_loader.cpp
	vk_renderer.cpp
)

add_library(Flit::Vulkan ALIAS VulkanSystem)

set_target_properties(VulkanSystem PROPERTIES
        EXPORT_NAME Vulkan
)

find_program(GLSLANG_VALIDATOR
    NAMES glslangValidator
    HINTS /usr/bin /usr/local/bin
    $ENV{VULKAN_SDK}/Bin/ $ENV{VULKAN_SDK}/Bin32/
    NO_CMAKE_FIND_ROOT_PATH
    REQUIRED
)

set(FLIT_VULKAN_GENERATED_DIR
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

file(GLOB_RECURSE FLIT_VULKAN_SHADER_INCLUDES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.glsl"
)

function(flit_embed_vulkan_shader filename symbol)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${filename}")
    set(output "${FLIT_VULKAN_GENERATED_DIR}/${filename}.h")
    
    add_custom_command(
            OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${FLIT_VULKAN_GENERATED_DIR}"
            COMMAND "${GLSLANG_VALIDATOR}"
                -V
                "--target-env" "vulkan1.3"
                "-I${CMAKE_CURRENT_SOURCE_DIR}/shaders"
                --vn "${symbol}"
                -o "${output}"
                "${source}"
            DEPENDS
                "${source}"
                "${FLIT_VULKAN_SHADER_INCLUDES}"
                "${GLSLANG_VALIDATOR}"
            COMMENT "Compling and embedding Flit Shader ${filename}"
            VERBATIM
    )

    set(FLIT_VULKAN_SHADER_HEADERS
            ${FLIT_VULKAN_SHADER_HEADERS}
            "${output}"
            PARENT_SCOPE
    )
endfunction()

flit_embed_vulkan_shader(mesh.vert flit_mesh_vert_spirv)
flit_embed_vulkan_shader(mesh.frag flit_mesh_frag_spirv)
flit_embed_vulkan_shader(fullscreen.vert flit_fullscreen_vert_spirv)
flit_embed_vulkan_shader(textured.vert flit_textured_vert_spirv)
flit_embed_vulkan_shader(textured.frag flit_textured_frag_spirv)

add_custom_target(FlitVulkanShaders ALL
        DEPENDS ${SPIRV_BINARY_FILES}
)

add_dependencies(VulkanSystem FlitVulkanShaders)
target_sources(VulkanSystem PRIVATE ${FLIT_VULKAN_SHADER_HEADERS})

target_compile_definitions(VulkanSystem PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)

target_include_directories(VulkanSystem
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${FLIT_VULKAN_GENERATED_DIR}"
)

target_link_libraries(VulkanSystem
    PUBLIC
        Flit::Core
        Flit::SDL
        Vulkan::Vulkan
    PRIVATE
        fastgltf::fastgltf
        GPUOpen::VulkanMemoryAllocator
        vk-bootstrap::vk-bootstrap
)

install(
        TARGETS VulkanSystem
        EXPORT FlitTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)