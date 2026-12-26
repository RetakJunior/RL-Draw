# This subdirectory is evaluated in the private, patched engine build.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/../bin")
find_package(XCB REQUIRED COMPONENTS XCB)
remove_definitions(-DTRANSLATION_DOMAIN="krita")
add_compile_definitions(TRANSLATION_DOMAIN="rldraw")
add_library(rlbridge STATIC
    app/RLApplication.cpp
    bridge/RLBrushEngine.cpp
    bridge/RLCanvasController.cpp
    bridge/RLRaster.cpp
    bridge/RLHistoryManager.cpp)
target_include_directories(rlbridge PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rlbridge PUBLIC Qt6::Widgets PRIVATE
    kritalibbrush kritaimage kritapigment kritacommand KF6::ConfigCore KF6::I18n XCB::XCB)
add_dependencies(rlbridge kritalcmsengine)

# The license viewer is available offline, including in an uninstalled build.
set(notices "RL Draw 0.1.0 — GNU GPL v3\n\nÇizim motoru: Krita, © Krita geliştiricileri\nhttps://krita.org\n\n")
file(GLOB licenses "${CMAKE_SOURCE_DIR}/LICENSES/*.txt")
foreach(path "${RLDRAW_ROOT}/LICENSE" "${CMAKE_SOURCE_DIR}/krita/data/aboutdata/developers.txt"
        "${CMAKE_SOURCE_DIR}/krita/data/aboutdata/credits.txt"
        "${CMAKE_SOURCE_DIR}/krita/data/aboutdata/libraries.txt" ${licenses})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    get_filename_component(title "${path}" NAME)
    file(READ "${path}" contents)
    string(APPEND notices "\n\n${title}\n\n${contents}")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/notices.txt" CONTENT "@notices@" @ONLY)
add_library(rlwindow STATIC ui/RLMainWindow.cpp ui/RLCanvasWidget.cpp rendering/RLCanvasRenderer.cpp)
target_link_libraries(rlwindow PUBLIC rlbridge Qt6::OpenGLWidgets Qt6::OpenGL)
qt_add_resources(rlwindow rllicenses PREFIX "/licenses"
    BASE "${CMAKE_CURRENT_BINARY_DIR}" FILES "${CMAKE_CURRENT_BINARY_DIR}/notices.txt")
add_executable(rldraw app/main.cpp)
target_link_libraries(rldraw PRIVATE rlwindow)
add_custom_target(rldraw-all DEPENDS rldraw)
if(RLDRAW_TESTS)
    add_subdirectory("${RLDRAW_ROOT}/tests" rldraw-tests)
endif()
