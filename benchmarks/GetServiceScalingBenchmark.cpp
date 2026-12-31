#include <Skirnir/DependencyInjection.hpp>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <random>
#include <utility>
#include <vector>

namespace
{
    constexpr std::size_t kMaxServiceCount = 256;

    template <std::size_t Index>
    struct NumberedService
    {
    };

    // Service types only exist at compile time; this table lets the number of
    // registrations be chosen at run time.
    struct ServiceOperations
    {
        void (*registerIn)(skr::ServiceCollection&, skr::LifeTime);
        void (*resolveFrom)(skr::ServiceProvider&);
    };

    template <typename TService>
    void Register(skr::ServiceCollection& services, skr::LifeTime lifeTime)
    {
        switch (lifeTime)
        {
            case skr::LifeTime::Singleton:
                services.AddSingleton<TService>();
                break;
            case skr::LifeTime::Scoped:
                services.AddScoped<TService>();
                break;
            case skr::LifeTime::Transient:
                services.AddTransient<TService>();
                break;
        }
    }

    template <typename TService>
    void Resolve(skr::ServiceProvider& provider)
    {
        benchmark::DoNotOptimize(provider.GetService<TService>());
    }

    template <std::size_t... Indices>
    constexpr auto MakeOperationsTable(std::index_sequence<Indices...>)
    {
        return std::array<ServiceOperations, sizeof...(Indices)> {
            ServiceOperations { &Register<NumberedService<Indices>>,
                                &Resolve<NumberedService<Indices>> }...
        };
    }

    constexpr auto kOperations =
        MakeOperationsTable(std::make_index_sequence<kMaxServiceCount> {});

    constexpr std::size_t kHotServiceCount = 4;

    // Resolving every service measures a large application, including the code
    // of each GetService instantiation. Resolving a fixed few isolates the cost
    // that the container size alone adds to a lookup.
    enum class Resolved
    {
        AllServices,
        FixedSubset,
    };

    void GetServiceByServiceCount(benchmark::State& state,
                                  skr::LifeTime lifeTime, Resolved resolved)
    {
        const auto serviceCount = static_cast<std::size_t>(state.range(0));

        skr::ServiceCollection services;
        for (std::size_t index = 0; index < serviceCount; ++index)
        {
            kOperations[index].registerIn(services, lifeTime);
        }

        const auto root     = services.CreateServiceProvider();
        const auto scope    = root->CreateServiceScope();
        const auto provider = lifeTime == skr::LifeTime::Scoped
                                  ? scope->GetServiceProvider()
                                  : root;

        std::vector<ServiceOperations> resolutionOrder(
            kOperations.begin(), kOperations.begin() + serviceCount);

        std::ranges::shuffle(resolutionOrder, std::mt19937 { 42 });
        if (resolved == Resolved::FixedSubset)
        {
            resolutionOrder.resize(kHotServiceCount);
        }

        for (const auto& operations : resolutionOrder)
        {
            operations.resolveFrom(*provider);
        }

        std::size_t next = 0;
        for (auto _ : state)
        {
            resolutionOrder[next].resolveFrom(*provider);
            next = next + 1 == resolutionOrder.size() ? 0 : next + 1;
        }

        state.SetItemsProcessed(state.iterations());
    }

    void ServiceCounts(benchmark::Benchmark* configured)
    {
        configured->RangeMultiplier(4)->Range(kHotServiceCount,
                                              kMaxServiceCount);
    }

    BENCHMARK_CAPTURE(GetServiceByServiceCount, SingletonAll,
                      skr::LifeTime::Singleton, Resolved::AllServices)
        ->Apply(ServiceCounts);
    BENCHMARK_CAPTURE(GetServiceByServiceCount, SingletonHot,
                      skr::LifeTime::Singleton, Resolved::FixedSubset)
        ->Apply(ServiceCounts);
    BENCHMARK_CAPTURE(GetServiceByServiceCount, ScopedAll,
                      skr::LifeTime::Scoped, Resolved::AllServices)
        ->Apply(ServiceCounts);
    BENCHMARK_CAPTURE(GetServiceByServiceCount, ScopedHot,
                      skr::LifeTime::Scoped, Resolved::FixedSubset)
        ->Apply(ServiceCounts);
    BENCHMARK_CAPTURE(GetServiceByServiceCount, TransientAll,
                      skr::LifeTime::Transient, Resolved::AllServices)
        ->Apply(ServiceCounts);
    BENCHMARK_CAPTURE(GetServiceByServiceCount, TransientHot,
                      skr::LifeTime::Transient, Resolved::FixedSubset)
        ->Apply(ServiceCounts);
} // namespace
