include(FetchContent)

set(BENCHMARK_ENABLE_TESTING OFF)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF)
set(BENCHMARK_ENABLE_INSTALL OFF)

FetchContent_Declare(
        google-benchmark
        GIT_REPOSITORY "https://github.com/google/benchmark.git"
        GIT_TAG "v1.9.5"
)
FetchContent_MakeAvailable(google-benchmark)

add_executable(SkirnirBenchmarks
        GetServiceBenchmark.cpp
        KeyedAndMultiBenchmark.cpp
        ScopeBenchmark.cpp
        GetServiceScalingBenchmark.cpp)

target_link_libraries(SkirnirBenchmarks
        PRIVATE skirnir::skirnir benchmark::benchmark_main)
