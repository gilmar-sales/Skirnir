cmake_minimum_required(VERSION 3.30)

project(SkirnirTest LANGUAGES C CXX VERSION 0.15.2)

set(CMAKE_CXX_STANDARD 26)

FetchContent_Declare(
        gtest
        GIT_REPOSITORY "https://github.com/google/googletest"
        GIT_TAG "v1.17.0"
)
FetchContent_MakeAvailable(gtest)

include(GoogleTest)

file(GLOB_RECURSE TESTS_SRC
        "src/*.cpp"
)

# The cross-module checks need a second module, so they only exist when
# Skirnir itself is a shared library.
if (NOT SKIRNIR_BUILD_SHARED)
    list(FILTER TESTS_SRC EXCLUDE REGEX "SharedModuleSpec\\.cpp$")
endif ()

add_executable(SkirnirTest_run ${TESTS_SRC})

target_link_libraries(SkirnirTest_run skirnir::skirnir gtest gtest_main)

if (SKIRNIR_BUILD_SHARED)
    add_library(SkirnirProbe SHARED probe/ProbeModule.cpp)

    target_compile_definitions(SkirnirProbe PRIVATE SKIRNIR_PROBE_BUILDING)
    target_link_libraries(SkirnirProbe PRIVATE skirnir::skirnir)

    target_include_directories(SkirnirTest_run PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(SkirnirTest_run SkirnirProbe)

    # Windows looks for DLLs next to the executable. Copy before test
    # discovery runs, since discovery launches the executable.
    add_custom_command(TARGET SkirnirTest_run POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:skirnir>
            $<TARGET_FILE:SkirnirProbe>
            $<TARGET_FILE_DIR:SkirnirTest_run>
            VERBATIM)
endif ()

gtest_discover_tests(SkirnirTest_run)

option(SKIRNIR_BUILD_BENCH "Build the logging microbenchmark" OFF)
if(${SKIRNIR_BUILD_BENCH})
  add_subdirectory(bench)
endif()
