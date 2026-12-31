#include <Skirnir/DependencyInjection.hpp>

#include <benchmark/benchmark.h>

#include <vector>

namespace
{
    struct ScopedService
    {
    };

    skr::ServiceProvider& RootProvider()
    {
        static const auto provider = skr::ServiceCollection()
                                         .AddScoped<ScopedService>()
                                         .CreateServiceProvider();

        return *provider;
    }

    void CreateScopeWithLiveScopes(benchmark::State& state)
    {
        std::vector<skr::Arc<skr::ServiceScope>> liveScopes;
        for (auto index = 0; index < state.range(0); ++index)
        {
            liveScopes.push_back(RootProvider().CreateServiceScope());
        }

        for (auto _ : state)
        {
            benchmark::DoNotOptimize(RootProvider().CreateServiceScope());
        }
    }

    void CreateScopeConcurrently(benchmark::State& state)
    {
        for (auto _ : state)
        {
            benchmark::DoNotOptimize(RootProvider().CreateServiceScope());
        }

        state.SetItemsProcessed(state.iterations());
    }

    BENCHMARK(CreateScopeWithLiveScopes)
        ->Arg(0)
        ->Arg(100)
        ->Arg(1000)
        ->Arg(10000);
    BENCHMARK(CreateScopeConcurrently)->ThreadRange(1, 8)->UseRealTime();
} // namespace
