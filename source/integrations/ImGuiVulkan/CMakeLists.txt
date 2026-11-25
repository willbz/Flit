add_library(ImGuiVulkanIntegration STATIC
		ImGuiVulkanSystem.cpp
)

add_library(Flit::ImGuiVulkan ALIAS ImGuiVulkanIntegration)

set_target_properties(ImGuiVulkanIntegration PROPERTIES
		EXPORT_NAME ImGuiVulkan
)

target_include_directories(ImGuiVulkanIntegration PUBLIC
		$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
		$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(ImGuiVulkanIntegration
	PUBLIC
		Flit::Core
	PRIVATE
		Flit::SDL
		Flit::Vulkan
		Vulkan::Vulkan
		SDL3::SDL3
		imgui::imgui
)

install(
		TARGETS ImGuiVulkanIntegration
		EXPORT FlitTargets
		ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
		LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
		RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
		INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
