cmake_minimum_required(VERSION 3.28)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


project(Skirnir LANGUAGES CXX VERSION 0.26.0)

set(CMAKE_CXX_STANDARD 26)

option(SKIRNIR_USE_FMT "Use the fmt library for logging" OFF)
option(SKIRNIR_BUILD_SHARED
        "Build Skirnir as a shared library (skirnir.dll / libskirnir.so)" OFF)

if (NOT TARGET skirnir)

    include(FetchContent)

    file(GLOB_RECURSE SKIRNIR_SRC src/**.cpp)

    if (SKIRNIR_BUILD_SHARED)
        # Every module must share one copy of the process-wide state
        # (type-name registry, logger scope stack). Consumers import it.
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)

        add_library(skirnir SHARED ${SKIRNIR_SRC})

        target_compile_definitions(skirnir PRIVATE SKIRNIR_BUILDING_DLL)
    else ()
        add_library(skirnir STATIC ${SKIRNIR_SRC})

        target_compile_definitions(skirnir PUBLIC SKIRNIR_STATIC)
    endif ()

    add_library(skirnir::skirnir ALIAS skirnir)

    target_compile_definitions(skirnir PUBLIC -DSKIRNIR_USE_SIMDJSON)

    FetchContent_Declare(
            simdjson
            GIT_REPOSITORY "https://github.com/simdjson/simdjson.git"
            GIT_TAG "v5.4.1"
            GIT_SHALLOW TRUE
    )
    set(SIMDJSON_STATIC_REFLECTION_MODE ON CACHE STRING "" FORCE)
    set(SIMDJSON_DEVELOPER_MODE OFF CACHE BOOL "" FORCE)
    set(SIMDJSON_BUILD_STATIC_LIB OFF CACHE BOOL "" FORCE)
    set(SIMDJSON_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SIMDJSON_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(SIMDJSON_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(simdjson)

    target_link_libraries(skirnir simdjson::simdjson)
    target_include_directories(skirnir PRIVATE ${simdjson_SOURCE_DIR}/include)

    if (${SKIRNIR_USE_FMT})
        target_compile_definitions(skirnir PUBLIC -DSKIRNIR_USE_FMT)

        FetchContent_Declare(
                fmt
                GIT_REPOSITORY "https://github.com/fmtlib/fmt.git"
                GIT_TAG "12.1.0"
        )
        FetchContent_MakeAvailable(fmt)

        target_link_libraries(skirnir fmt::fmt)
    elseif (CMAKE_COMPILER_IS_GNUCXX)
        target_link_libraries(skirnir stdc++exp)
    endif ()
endif ()

target_include_directories(skirnir PUBLIC include)

target_precompile_headers(skirnir PUBLIC <Skirnir/Common.hpp>)

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(skirnir PUBLIC -freflection)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(skirnir PUBLIC /experimental:reflection)
endif ()

install(TARGETS skirnir)

install(DIRECTORY include/
        DESTINATION include
)

option(BUILD_SKIRNIR_EXAMPLES OFF CACHE)
option(BUILD_SKIRNIR_TESTS OFF CACHE)
option(BUILD_SKIRNIR_BENCH OFF CACHE)
option(BUILD_SKIRNIR_BENCHMARKS "Build the Google Benchmark suite"
        ${PROJECT_IS_TOP_LEVEL})

if (${CMAKE_CURRENT_SOURCE_DIR} STREQUAL ${CMAKE_SOURCE_DIR})
    set(BUILD_SKIRNIR_EXAMPLES ON)
    set(BUILD_SKIRNIR_TESTS ON)
    set(BUILD_SKIRNIR_BENCH ON)
endif ()

if (${BUILD_SKIRNIR_EXAMPLES})
    add_subdirectory(examples)
endif ()

if (${BUILD_SKIRNIR_TESTS})
    enable_testing()
    set(SKIRNIR_BUILD_BENCH ${BUILD_SKIRNIR_BENCH} CACHE BOOL "" FORCE)
    add_subdirectory(test)
endif ()

if (BUILD_SKIRNIR_BENCHMARKS)
    add_subdirectory(benchmarks)
endif ()
