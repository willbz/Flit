add_library(AudioSystem STATIC
    AudioSystem.cpp
    AudioMixer.cpp
)

add_library(Flit::Audio ALIAS AudioSystem)

set_target_properties(AudioSystem PROPERTIES
        EXPORT_NAME Audio
)

target_link_libraries(AudioSystem
    PUBLIC
        Flit::Core
        miniaudio::miniaudio
)

target_include_directories(AudioSystem PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(
        TARGETS AudioSystem
        EXPORT FlitTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)