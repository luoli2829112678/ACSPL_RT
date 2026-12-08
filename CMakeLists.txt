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

add_library(acspl_core STATIC src/compiler.cpp src/runtime.cpp src/native.cpp src/system.cpp
    src/functions.cpp functions/host_functions.cpp src/cli.cpp)
add_library(ACSPL::ACSPL ALIAS acspl_core)
target_compile_features(acspl_core PUBLIC cxx_std_17)
target_include_directories(acspl_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/functions"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/embedded")

add_executable(acspl tests/main.cpp tests/Test.cpp tests/Test.h)
target_link_libraries(acspl PRIVATE ACSPL::ACSPL)
target_include_directories(acspl PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(acspl PRIVATE ACSPL_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

include(CTest)
if(BUILD_TESTING)
    add_test(NAME selected_cpp_test COMMAND acspl)
    add_test(NAME bus_demo COMMAND acspl test-bus)
    add_test(NAME load_timing COMMAND acspl test-load)
    add_test(NAME runtime_regression COMMAND acspl test-runtime)
    add_test(NAME control_flow COMMAND acspl test-flow)
    add_test(NAME mixed_nesting COMMAND acspl test-nesting)
    add_test(NAME external_host_functions COMMAND acspl test-host)
    add_test(NAME block_single_cycle COMMAND acspl test-block)
    add_test(NAME compatibility COMMAND acspl test-compat)
    add_test(NAME edited_timing_script COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/edited_timing.cmake")
    add_test(NAME cli_check COMMAND acspl check "${CMAKE_CURRENT_SOURCE_DIR}/tests/demo.prg")
    add_test(NAME cli_run COMMAND acspl run "${CMAKE_CURRENT_SOURCE_DIR}/tests/demo.prg"
        --set ready=1 --set gain=3 --set feedback=4)
    add_test(NAME cli_debug COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/debug.cmake")
    add_test(NAME vendor_axis COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_axis.cmake")
    add_test(NAME vendor_expressions COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_expressions.cmake")
    add_test(NAME vendor_matrix COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_matrix.cmake")
    add_test(NAME vendor_display COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_display.cmake")
    add_test(NAME vendor_arrays COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:acspl>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_arrays.cmake")
    add_executable(acspl_vendor_globals tests/vendor_globals.cpp)
    target_link_libraries(acspl_vendor_globals PRIVATE ACSPL::ACSPL)
    add_test(NAME vendor_globals COMMAND acspl_vendor_globals "${CMAKE_CURRENT_BINARY_DIR}")
    add_executable(acspl_vendor_flow tests/vendor_flow.cpp)
    target_link_libraries(acspl_vendor_flow PRIVATE ACSPL::ACSPL)
    add_test(NAME vendor_flow COMMAND acspl_vendor_flow "${CMAKE_CURRENT_BINARY_DIR}")
    if(NOT CMAKE_CROSSCOMPILING)
        set(ACSPL_NATIVE_TEST_DIR "${CMAKE_CURRENT_BINARY_DIR}/vendor_native")
        add_custom_command(
            OUTPUT "${ACSPL_NATIVE_TEST_DIR}/acspl.cpp" "${ACSPL_NATIVE_TEST_DIR}/acspl.h"
            COMMAND $<TARGET_FILE:acspl> compile "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_native.prg" "${ACSPL_NATIVE_TEST_DIR}"
            DEPENDS acspl "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor_native.prg"
            VERBATIM)
        add_executable(acspl_vendor_native tests/vendor_native.cpp
            "${ACSPL_NATIVE_TEST_DIR}/acspl.cpp" functions/host_functions.cpp)
        target_include_directories(acspl_vendor_native PRIVATE "${ACSPL_NATIVE_TEST_DIR}")
        add_test(NAME vendor_native COMMAND acspl_vendor_native)
    endif()
endif()
