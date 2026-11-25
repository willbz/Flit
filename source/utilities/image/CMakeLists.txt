add_library(FlitImage STATIC
    ImageLoader.cpp
)

add_library(Flit::Image ALIAS FlitImage)

set_target_properties(FlitImage PROPERTIES
    EXPORT_NAME Image
)

target_link_libraries(FlitImage
    PUBLIC
        Flit::Core
    PRIVATE
        stb::stb
)

target_include_directories(FlitImage PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(
        TARGETS FlitImage
        EXPORT FlitTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)