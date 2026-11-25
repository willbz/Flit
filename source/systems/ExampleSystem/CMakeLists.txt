add_library(ExampleSystem OBJECT
		ExampleSystem.cpp
)
target_link_libraries(ExampleSystem PUBLIC Flit::Core)
target_include_directories(ExampleSystem PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})