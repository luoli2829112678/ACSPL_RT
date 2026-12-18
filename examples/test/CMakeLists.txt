cmake_minimum_required(VERSION 3.20)
project(ACSPL_RT_ExampleTests LANGUAGES CXX)

# 本文件是 examples/test 的独立测试工程。
# 根工程 CMakeLists.txt 不引用 examples/test，因此删除整个 test 目录后根工程仍可正常配置和编译。
# 需要运行回归时，单独配置本目录：
#   cmake -S examples/test -B build/test-examples -G "MinGW Makefiles"
#   cmake --build build/test-examples --parallel
#   ctest --test-dir build/test-examples --output-on-failure --parallel 8

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/fp:precise /utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fno-fast-math -ffp-contract=off)
endif()

get_filename_component(ACSPL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# 只为测试工程引入根工程，复用 HRAPL 静态库。关闭根工程自己的 CTest 用例，避免重复。
set(BUILD_TESTING OFF CACHE BOOL "Build ACSPL root CTest targets" FORCE)
add_subdirectory("${ACSPL_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/acspl_root" EXCLUDE_FROM_ALL)

enable_testing()

# 每个叶子目录（examples/test/<类别>/<例程>/）包含一个 main.cpp 和一个 program.pro。
file(GLOB_RECURSE ACSPL_EXAMPLE_MAINS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*/*/main.cpp")
if(NOT ACSPL_EXAMPLE_MAINS)
    message(FATAL_ERROR "examples/test 下未找到例程 main.cpp")
endif()

foreach(ACSPL_MAIN IN LISTS ACSPL_EXAMPLE_MAINS)
    get_filename_component(ACSPL_CASE_DIR "${ACSPL_MAIN}" DIRECTORY)
    get_filename_component(ACSPL_CASE_NAME "${ACSPL_CASE_DIR}" NAME)
    get_filename_component(ACSPL_CATEGORY_DIR "${ACSPL_CASE_DIR}" DIRECTORY)
    get_filename_component(ACSPL_CATEGORY "${ACSPL_CATEGORY_DIR}" NAME)
    string(REGEX REPLACE "[^A-Za-z0-9_]" "_" ACSPL_TARGET
        "example_${ACSPL_CATEGORY}_${ACSPL_CASE_NAME}")

    add_executable(${ACSPL_TARGET} "${ACSPL_MAIN}")
    target_link_libraries(${ACSPL_TARGET} PRIVATE ACSPL::ACSPL)
    target_include_directories(${ACSPL_TARGET} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${ACSPL_ROOT}/src")
    target_compile_definitions(${ACSPL_TARGET} PRIVATE
        ACSPL_TEST_SCRIPT="${ACSPL_CASE_DIR}/program.pro"
        ACSPL_TEST_REPO_ROOT="${ACSPL_ROOT}"
        ACSPL_TEST_CXX="${CMAKE_CXX_COMPILER}")

    add_test(NAME "${ACSPL_CATEGORY}/${ACSPL_CASE_NAME}" COMMAND ${ACSPL_TARGET})
    set_tests_properties("${ACSPL_CATEGORY}/${ACSPL_CASE_NAME}" PROPERTIES
        WORKING_DIRECTORY "${ACSPL_CASE_DIR}"
        LABELS "${ACSPL_CATEGORY}")
endforeach()
