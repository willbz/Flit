add_library(FlitCollision STATIC
        CollisionWorld2D.cpp
        CollisionWorld3D.cpp
)

add_library(Flit::Collision ALIAS FlitCollision)

set_target_properties(FlitCollision PROPERTIES
        EXPORT_NAME Collision
)

target_link_libraries(FlitCollision PUBLIC
        Flit::Core
)

target_include_directories(FlitCollision
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(
        TARGETS FlitCollision
        EXPORT FlitTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)