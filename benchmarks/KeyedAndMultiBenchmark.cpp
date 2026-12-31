#include <Skirnir/DependencyInjection.hpp>

#include <benchmark/benchmark.h>

namespace
{
    class IPlugin
    {
      public:
        virtual ~IPlugin() = default;
    };

    class KeyedPlugin : public IPlugin
    {
    };

    class FirstPlugin : public IPlugin
    {
    };

    class SecondPlugin : public IPlugin
    {
    };

    skr::ServiceProvider& RootProvider()
    {
        static const auto provider =
            skr::ServiceCollection()
                .AddKeyedSingleton<IPlugin, KeyedPlugin>("keyed")
                .AddSingleton<IPlugin, FirstPlugin>()
                .AddSingleton<IPlugin, SecondPlugin>()
                .CreateServiceProvider();

        return *provider;
    }

    void GetKeyedService(benchmark::State& state)
    {
        for (auto _ : state)
        {
            benchmark::DoNotOptimize(
                RootProvider().GetKeyedService<IPlugin>("keyed"));
        }

        state.SetItemsProcessed(state.iterations());
    }

    void GetServices(benchmark::State& state)
    {
        for (auto _ : state)
        {
            benchmark::DoNotOptimize(RootProvider().GetServices<IPlugin>());
        }

        state.SetItemsProcessed(state.iterations());
    }

    BENCHMARK(GetKeyedService)->ThreadRange(1, 8)->UseRealTime();
    BENCHMARK(GetServices)->ThreadRange(1, 8)->UseRealTime();
} // namespace
