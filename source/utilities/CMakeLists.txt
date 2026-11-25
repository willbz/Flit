if(FLIT_BUILD_COLLISION)
    add_subdirectory(collision)
endif()

if(FLIT_BUILD_IMAGE)
    add_subdirectory(image)
endif()

add_subdirectory(spatial)