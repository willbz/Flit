add_library(FlitSpatial INTERFACE)
add_library(Flit::Spatial ALIAS FlitSpatial)

set_target_properties(FlitSpatial PROPERTIES
    EXPORT_NAME Spatial
)

target_sources(FlitSpatial INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include/flit/utilities/spatial/UniformGrid2D.h>
)

target_link_libraries(FlitSpatial INTERFACE
    Flit::Core
)

target_include_directories(FlitSpatial INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(
        TARGETS FlitSpatial
        EXPORT FlitTargets
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)