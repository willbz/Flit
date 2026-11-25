find_package(spdlog CONFIG REQUIRED)

add_library(FlitLogging STATIC
	Logger.cpp
)

add_library(Flit::Logging ALIAS FlitLogging)

set_target_properties(FlitLogging PROPERTIES
	EXPORT_NAME Logging
)

target_include_directories(FlitLogging
	PUBLIC
		$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(FlitLogging
	PRIVATE
		spdlog::spdlog
)

install(
		TARGETS FlitLogging
		EXPORT FlitTargets
		ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
		LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
		RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
		INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)