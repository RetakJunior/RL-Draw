# Integrate the upstream desktop, including its XMLGUI, tools and dockers.
set_target_properties(krita PROPERTIES OUTPUT_NAME rldraw RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/../bin")
add_custom_target(rldraw-all DEPENDS krita)
function(rl_plugins dir)
    get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t IN LISTS targets)
        get_target_property(kind "${t}" TYPE)
        if(kind STREQUAL "MODULE_LIBRARY" AND t MATCHES "^krita")
            set_target_properties("${t}" PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/../lib/rldraw/plugins")
            add_dependencies(rldraw-all "${t}")
        endif()
    endforeach()
    get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(sub IN LISTS subdirs)
        rl_plugins("${sub}")
    endforeach()
endfunction()
rl_plugins("${CMAKE_SOURCE_DIR}/plugins")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(XCB REQUIRED GLOBAL COMPONENTS XCB)
target_sources(krita PRIVATE "${RLDRAW_ROOT}/src/desktop/Desktop.cpp")
target_sources(krita PRIVATE "${RLDRAW_ROOT}/src/desktop/Hub.cpp" "${RLDRAW_ROOT}/src/desktop/HubFiles.cpp")
target_include_directories(kritaui PRIVATE "${RLDRAW_ROOT}/src/desktop")
target_include_directories(krita PRIVATE "${CMAKE_SOURCE_DIR}/libs/store")
target_link_libraries(krita PRIVATE kritastore)
find_package(Qt6 REQUIRED COMPONENTS Quick Concurrent)
target_sources(krita PRIVATE "${RLDRAW_ROOT}/src/desktop/Gallery.cpp"
    "${RLDRAW_ROOT}/src/mobile/Replay.h" "${RLDRAW_ROOT}/src/mobile/Replay.cpp")
target_link_libraries(krita PRIVATE Qt6::Quick Qt6::Concurrent)
set_target_properties(krita PROPERTIES AUTOMOC ON)
target_compile_features(krita PRIVATE cxx_std_20)
target_sources(krita PRIVATE "${RLDRAW_ROOT}/src/desktop/BrushImport.cpp")
target_sources(krita PRIVATE "${RLDRAW_ROOT}/src/desktop/BrushPanel.cpp")
target_sources(krita PRIVATE "${RLDRAW_ROOT}/src/desktop/ClipImport.cpp")
target_link_libraries(krita PRIVATE sqlite3 kritalibbrush)
target_include_directories(krita PRIVATE "${CMAKE_SOURCE_DIR}/libs/brush")
target_link_libraries(krita PRIVATE XCB::XCB)
if(RLDRAW_TESTS)
    find_package(Qt6 REQUIRED GLOBAL COMPONENTS Test)
    target_compile_definitions(krita PRIVATE RLDRAW_TESTS)
    target_sources(krita PRIVATE "${RLDRAW_ROOT}/tests/DesktopSmoke.cpp")
    target_link_libraries(krita PRIVATE Qt6::Test)
endif()
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/desktop-data.stamp"
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/stage.py"
            "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}" "${CMAKE_BINARY_DIR}/.."
    COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/desktop-data.stamp"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/stage.py" "${CMAKE_CURRENT_LIST_DIR}/presets.py"
            "${RLDRAW_ROOT}/third_party/clip_to_psd/clip_to_psd.py"
            "${RLDRAW_ROOT}/third_party/clip_to_psd/LICENSE"
            "${RLDRAW_ROOT}/third_party/spectral/LICENSE"
            "${RLDRAW_ROOT}/resources/org.rldraw.RLDraw.svg"
            "${RLDRAW_ROOT}/resources/org.rldraw.RLDraw.desktop"
            "${RLDRAW_ROOT}/resources/org.rldraw.RLDraw.metainfo.xml"
            "${CMAKE_SOURCE_DIR}/.rldraw-stage"
    VERBATIM)
add_custom_target(rl-data DEPENDS "${CMAKE_BINARY_DIR}/desktop-data.stamp")
add_dependencies(rldraw-all rl-data)

# QML resolves the text editor's controls relative to the application binary.
if(TARGET kritaqmlcomponents)
    add_custom_target(rl-qml
        COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different
                "${CMAKE_BINARY_DIR}/bin/org/krita/components"
                "${CMAKE_BINARY_DIR}/../bin/org/krita/components"
        DEPENDS kritaqmlcomponents VERBATIM)
    add_dependencies(rldraw-all rl-qml)
endif()

add_subdirectory("${RLDRAW_ROOT}/src/media" "${CMAKE_BINARY_DIR}/rlmedia")
add_dependencies(rldraw-all kritarlmedia)
