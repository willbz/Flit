add_subdirectory(logging)

add_library(FlitCore STATIC
        services/ExecutablePath.cpp
)

add_library(Flit::Core ALIAS FlitCore)

set_target_properties(FlitCore PROPERTIES
        EXPORT_NAME Core
)

target_include_directories(FlitCore PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(FlitCore
        PUBLIC
            glm::glm
        PRIVATE
            Flit::Logging
)

install(
        TARGETS FlitCore
        EXPORT FlitTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)