cmake_minimum_required(VERSION 3.24)
project(RLDrawMobile VERSION 0.5.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Quick Concurrent Svg)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(../media/Surface.cpp PROPERTIES
        COMPILE_OPTIONS "$<$<CONFIG:Release>:-O3;-fno-math-errno>")
endif()
set(root "${CMAKE_CURRENT_SOURCE_DIR}/../..")
qt_add_executable(rldraw_mobile main.cpp Canvas.cpp Canvas.h Replay.cpp Replay.h ../media/Surface.cpp)
target_link_libraries(rldraw_mobile PRIVATE Qt6::Quick Qt6::Concurrent Qt6::Svg)
target_include_directories(rldraw_mobile PRIVATE ../media .)
set_target_properties(rldraw_mobile PROPERTIES
    MACOSX_BUNDLE TRUE MACOSX_BUNDLE_GUI_IDENTIFIER org.rldraw.mobile
    MACOSX_BUNDLE_BUNDLE_NAME "RL Draw"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
    QT_ANDROID_MIN_SDK_VERSION 26 QT_ANDROID_TARGET_SDK_VERSION 34)
file(GLOB icons CONFIGURE_DEPENDS icons/*.svg)
qt_add_resources(rldraw_mobile mobile PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES Main.qml ActionButton.qml ValueSlider.qml ${icons})
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(presets "${root}/cmake/native/presets.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${presets}")
execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${presets}"
    OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/brushes.json" COMMAND_ERROR_IS_FATAL ANY)
qt_add_resources(rldraw_mobile presets PREFIX "/" BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES "${CMAKE_CURRENT_BINARY_DIR}/brushes.json")
qt_add_resources(rldraw_mobile branding PREFIX "/" BASE "${root}" FILES
    "${root}/resources/org.rldraw.RLDraw.svg" "${root}/third_party/spectral/LICENSE" "${root}/LICENSE")
if(IOS)
    enable_language(OBJCXX)
    target_sources(rldraw_mobile PRIVATE Insets.mm)
    target_link_libraries(rldraw_mobile PRIVATE "-framework UIKit")
endif()
option(RL_MOBILE_TESTS "Run Qt Quick interaction tests" OFF)
if(RL_MOBILE_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    target_sources(rldraw_mobile PRIVATE "${root}/tests/mobile/Smoke.cpp")
    target_compile_definitions(rldraw_mobile PRIVATE RL_MOBILE_TESTS)
    target_link_libraries(rldraw_mobile PRIVATE Qt6::Test)
    add_executable(rl_physics "${root}/tests/MediaPhysics.cpp" ../media/Surface.cpp)
    target_include_directories(rl_physics PRIVATE ../media)
    target_link_libraries(rl_physics PRIVATE Qt6::Gui)
    add_test(NAME rl_physics COMMAND rl_physics)
    add_test(NAME rl_mobile COMMAND rldraw_mobile --smoke)
    set_tests_properties(rl_mobile PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()
