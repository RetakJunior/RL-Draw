if(POLICY CMP0225)
    cmake_policy(SET CMP0225 OLD)
endif()
include(ExternalProject)
set(RL_ENGINE_SOURCE "${PROJECT_SOURCE_DIR}/krita-master" CACHE PATH "Local engine snapshot")
set(RL_JOBS 2 CACHE STRING "Parallel compiler processes")
set(RL_STAGE "${PROJECT_BINARY_DIR}/engine-source")
set(RL_BINARY "${PROJECT_BINARY_DIR}/engine-build")
include("${PROJECT_SOURCE_DIR}/cmake/PrepareEngine.cmake")
ExternalProject_Add(engine
    SOURCE_DIR "${RL_STAGE}" BINARY_DIR "${RL_BINARY}"
    DOWNLOAD_COMMAND "" UPDATE_COMMAND "" INSTALL_COMMAND ""
    CMAKE_ARGS
        "-DRLDRAW_ROOT=${PROJECT_SOURCE_DIR}"
        "-DCMAKE_C_COMPILER=${RL_CC}" "-DCMAKE_CXX_COMPILER=${RL_CXX}"
        "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
        "-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG"
        -DBUILD_WITH_QT6=ON -DALLOW_UNSTABLE=QT6 -DBUILD_TESTING=OFF
        -DENABLE_UPDATERS=OFF -DFOUNDATION_BUILD=OFF -DUSE_EXTERNAL_RAQM=OFF
        -DCMAKE_DISABLE_FIND_PACKAGE_LibMyPaint=ON -DCMAKE_DISABLE_FIND_PACKAGE_SIP=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_PyQt6=ON -DKRITA_ENABLE_PCH=ON -DKRITA_USE_SURFACE_COLOR_MANAGEMENT_API=OFF
        "-DRLDRAW_TESTS=${BUILD_TESTING}"
    BUILD_ALWAYS TRUE USES_TERMINAL_BUILD TRUE
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --parallel ${RL_JOBS} --target rldraw-all)
add_custom_target(rldraw DEPENDS engine)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME rl_physics COMMAND "${PROJECT_BINARY_DIR}/bin/rl_physics")
    add_test(NAME rl_desktop COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/desktop.py"
             "${PROJECT_BINARY_DIR}/bin/rldraw")
    set_tests_properties(rl_desktop PROPERTIES TIMEOUT 140)
endif()
