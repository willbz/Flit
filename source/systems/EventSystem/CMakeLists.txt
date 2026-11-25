add_library(EventSystem STATIC
        EventSystem.cpp
)

add_library(Flit::Event ALIAS EventSystem)

set_target_properties(EventSystem PROPERTIES
        EXPORT_NAME Event
)

target_link_libraries(EventSystem PUBLIC Flit::Core)

target_include_directories(EventSystem PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(
        TARGETS EventSystem
        EXPORT FlitTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)