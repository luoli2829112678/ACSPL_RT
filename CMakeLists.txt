cmake_minimum_required(VERSION 3.20)
project(ACSPL_RT LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/fp:precise /utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fno-fast-math -ffp-contract=off)
endif()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    templates/acspl.h.in templates/acspl.cpp.in src/array_operations.hpp src/matrix_kernel.inc src/display_kernel.inc)
file(READ templates/acspl.h.in ACSPL_HEADER)
file(READ templates/acspl.cpp.in ACSPL_SOURCE)
file(READ src/matrix_kernel.inc ACSPL_MATRIX_KERNEL)
file(READ src/display_kernel.inc ACSPL_DISPLAY_KERNEL)
file(READ src/array_operations.hpp ACSPL_ARRAY_KERNEL)
string(REPLACE "#pragma once" "" ACSPL_ARRAY_KERNEL "${ACSPL_ARRAY_KERNEL}")
configure_file(src/templates.hpp.in embedded/templates.hpp @ONLY)

add_library(HRAPL STATIC src/compiler.cpp src/runtime.cpp src/native.cpp src/system.cpp
    src/functions.cpp functions/host_functions.cpp functions/system_variables.cpp src/cli.cpp)
set_target_properties(HRAPL PROPERTIES PREFIX "")
add_library(ACSPL::ACSPL ALIAS HRAPL)
target_compile_features(HRAPL PUBLIC cxx_std_17)
target_include_directories(HRAPL PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/functions"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/embedded")

add_executable(HRAPL_Test examples/main.cpp)
target_link_libraries(HRAPL_Test PRIVATE ACSPL::ACSPL)
target_include_directories(HRAPL_Test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(HRAPL_Test PRIVATE HRAPL_DEMO_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/examples/axis_motion.pro")

include(CTest)
if(BUILD_TESTING)
    add_executable(HRAPL_ProjectTests tests/project.cpp)
    target_link_libraries(HRAPL_ProjectTests PRIVATE ACSPL::ACSPL)
    target_include_directories(HRAPL_ProjectTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    add_test(NAME HRAPL_Project COMMAND HRAPL_ProjectTests)
    set_tests_properties(HRAPL_Project PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

