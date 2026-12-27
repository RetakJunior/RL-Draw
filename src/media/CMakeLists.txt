# Share include paths and generated configuration with the native paint operations.
get_directory_property(paintIncludes DIRECTORY "${CMAKE_SOURCE_DIR}/plugins/paintops/roundmarker" INCLUDE_DIRECTORIES)
include_directories(${paintIncludes})
find_package(Qt6 REQUIRED COMPONENTS Concurrent)
add_library(kritarlmedia MODULE MediaPlugin.cpp Surface.cpp)
target_link_libraries(kritarlmedia PRIVATE kritalibpaintop Qt6::Concurrent)
target_compile_features(kritarlmedia PRIVATE cxx_std_20)
set_target_properties(kritarlmedia PROPERTIES PREFIX "" AUTOMOC ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/../lib/rldraw/plugins")
if(RLDRAW_TESTS)
    add_executable(rl_physics "${RLDRAW_ROOT}/tests/MediaPhysics.cpp" Surface.cpp)
    target_compile_features(rl_physics PRIVATE cxx_std_20)
    target_include_directories(rl_physics PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(rl_physics PRIVATE Qt6::Gui)
    set_target_properties(rl_physics PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/../bin")
    add_dependencies(rldraw-all rl_physics)
endif()

# Optimize the inner pixel loops independently of the desktop's build flags.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(Surface.cpp PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Release>:-O3;-fno-math-errno>")
endif()
