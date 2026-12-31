#include <Skirnir/DependencyInjection.hpp>

#include <benchmark/benchmark.h>

#include <utility>

namespace
{
    struct Dependency
    {
    };

    struct SingletonService
    {
    };

    struct ScopedService
    {
    };

    struct TransientService
    {
    };

    struct TransientWithDependency
    {
        explicit TransientWithDependency(skr::Arc<Dependency> dependency) :
            dependency(std::move(dependency))
        {
        }

        skr::Arc<Dependency> dependency;
    };

    class IContract
    {
      public:
        virtual ~IContract() = default;
    };

    class Implementation : public IContract
    {
    };

    skr::ServiceProvider& RootProvider()
    {
        static const auto provider =
            skr::ServiceCollection()
                .AddSingleton<Dependency>()
                .AddSingleton<SingletonService>()
                .AddSingleton<IContract, Implementation>()
                .AddScoped<ScopedService>()
                .AddTransient<TransientService>()
                .AddTransient<TransientWithDependency>()
                .CreateServiceProvider();

        return *provider;
    }

    template <typename TService>
    void ResolveRepeatedly(benchmark::State&     state,
                           skr::ServiceProvider& provider)
    {
        // Keeps first-time construction of cached services out of the timing.
        provider.GetService<TService>();

        for (auto _ : state)
        {
            benchmark::DoNotOptimize(provider.GetService<TService>());
        }

        state.SetItemsProcessed(state.iterations());
    }

    template <typename TService>
    void GetServiceFromRoot(benchmark::State& state)
    {
        ResolveRepeatedly<TService>(state, RootProvider());
    }

    // Each thread owns its scope, as concurrent requests would.
    void GetServiceFromScope(benchmark::State& state)
    {
        const auto scope = RootProvider().CreateServiceScope();

        ResolveRepeatedly<ScopedService>(state, *scope->GetServiceProvider());
    }

    void CreateScopeAndResolve(benchmark::State& state)
    {
        for (auto _ : state)
        {
            const auto scope = RootProvider().CreateServiceScope();

            benchmark::DoNotOptimize(
                scope->GetServiceProvider()->GetService<ScopedService>());
        }
    }

    constexpr int kMaxThreads = 8;

    BENCHMARK(GetServiceFromRoot<SingletonService>)
        ->ThreadRange(1, kMaxThreads)
        ->UseRealTime();
    BENCHMARK(GetServiceFromRoot<IContract>);
    BENCHMARK(GetServiceFromScope)->ThreadRange(1, kMaxThreads)->UseRealTime();
    BENCHMARK(GetServiceFromRoot<TransientService>)
        ->ThreadRange(1, kMaxThreads)
        ->UseRealTime();
    BENCHMARK(GetServiceFromRoot<TransientWithDependency>);
    BENCHMARK(CreateScopeAndResolve);
} // namespace
