// Service resolution microbenchmark.
//
// Measures ServiceProvider resolution under the double-checked locking
// scheme used for singleton, keyed-singleton and scoped instances:
//   1. Transient baseline     always constructs; reference for the cost of
//                             a resolution that bypasses every cache.
//   2. Singleton hit, 1 thr.  hot path, no contention.
//   3. Singleton hit, N thr.  hot path, shared-lock readers only.
//   4. Scoped hit, N thr.     each thread on its own scope (typical request
//                             pattern), so the scope cache is uncontended.
//   5. Singleton cold race    N threads race the first construction on a
//                             fresh provider. Reports the mean round time
//                             and verifies the factory ran exactly once.
//
// Thread creation is excluded: workers are spawned and parked before the
// clock starts. Time runs from release to the last worker finishing its
// operations. Dependency-free, so the CMake build stays self-contained.

#include <Skirnir/DependencyInjection.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;

    std::atomic<int>            gLeafCtor { 0 };
    std::atomic<std::uintptr_t> gSink { 0 };

    struct Leaf
    {
        Leaf() { gLeafCtor.fetch_add(1, std::memory_order_relaxed); }
    };

    struct Service
    {
        explicit Service(SKIRNIR_NAMESPACE::Arc<Leaf> leaf) :
            leaf(std::move(leaf))
        {
        }
        SKIRNIR_NAMESPACE::Arc<Leaf> leaf;
    };

    struct Scoped
    {
    };

    struct Transient
    {
    };

    /// Runs @p body(t) on @p threads workers released together. Returns
    /// seconds from release until the last worker finishes.
    template <typename Body>
    double RunThreads(int threads, Body&& body)
    {
        std::atomic<int>               ready { 0 };
        std::atomic<bool>              go { false };
        std::vector<Clock::time_point> ends(threads);
        std::vector<std::thread>       workers;
        workers.reserve(threads);

        for (int t = 0; t < threads; ++t)
        {
            workers.emplace_back([&, t] {
                ready.fetch_add(1, std::memory_order_release);
                while (!go.load(std::memory_order_acquire))
                    std::this_thread::yield();
                body(t);
                ends[t] = Clock::now();
            });
        }

        while (ready.load(std::memory_order_acquire) < threads)
            std::this_thread::yield();

        const auto start = Clock::now();
        go.store(true, std::memory_order_release);
        for (auto& w : workers)
            w.join();

        Clock::time_point last = start;
        for (const auto& e : ends)
            if (e > last)
                last = e;
        return std::chrono::duration<double>(last - start).count();
    }

    void Report(const char* name, double seconds, std::uint64_t ops)
    {
        const double nsPerOp    = seconds * 1e9 / static_cast<double>(ops);
        const double mopsPerSec = static_cast<double>(ops) / seconds / 1e6;
        std::printf("%-34s %10.1f ns/op %12.2f Mops/s\n", name, nsPerOp,
                    mopsPerSec);
    }
} // namespace

int main()
{
    constexpr std::uint64_t kOps    = 2'000'000; // per thread, hit cases
    constexpr int           kRounds = 300;       // cold race rounds
    const int hw      = static_cast<int>(std::thread::hardware_concurrency());
    const int threads = hw >= 8 ? 8 : (hw > 0 ? hw : 4);

    std::printf("Skirnir service resolution benchmark (threads=%d)\n\n",
                threads);

    auto root = SKIRNIR_NAMESPACE::ServiceCollection()
                    .AddTransient<Transient>()
                    .AddSingleton<Leaf>()
                    .AddSingleton<Service>()
                    .AddScoped<Scoped>()
                    .CreateServiceProvider();

    // 1. Transient baseline (single thread).
    {
        double s = RunThreads(1, [&](int) {
            std::uintptr_t acc = 0;
            for (std::uint64_t i = 0; i < kOps; ++i)
                acc += reinterpret_cast<std::uintptr_t>(
                    root->GetService<Transient>().get());
            gSink.fetch_xor(acc, std::memory_order_relaxed);
        });
        Report("transient (1 thread)", s, kOps);
    }

    // 2. Singleton hit, single thread.
    {
        root->GetService<Leaf>(); // warm
        double s = RunThreads(1, [&](int) {
            std::uintptr_t acc = 0;
            for (std::uint64_t i = 0; i < kOps; ++i)
                acc += reinterpret_cast<std::uintptr_t>(
                    root->GetService<Leaf>().get());
            gSink.fetch_xor(acc, std::memory_order_relaxed);
        });
        Report("singleton hit (1 thread)", s, kOps);
    }

    // 3. Singleton hit, N threads on one provider.
    {
        root->GetService<Leaf>(); // warm
        double s = RunThreads(threads, [&](int) {
            std::uintptr_t acc = 0;
            for (std::uint64_t i = 0; i < kOps; ++i)
                acc += reinterpret_cast<std::uintptr_t>(
                    root->GetService<Leaf>().get());
            gSink.fetch_xor(acc, std::memory_order_relaxed);
        });
        Report("singleton hit (N threads)", s,
               kOps * static_cast<std::uint64_t>(threads));
    }

    // 4. Scoped hit, N threads, one scope per thread.
    {
        std::vector<SKIRNIR_NAMESPACE::Arc<SKIRNIR_NAMESPACE::ServiceProvider>>
            scopes;
        for (int t = 0; t < threads; ++t)
        {
            scopes.push_back(root->CreateServiceScope()->GetServiceProvider());
            scopes.back()->GetService<Scoped>(); // warm
        }
        double s = RunThreads(threads, [&](int t) {
            std::uintptr_t acc = 0;
            for (std::uint64_t i = 0; i < kOps; ++i)
                acc += reinterpret_cast<std::uintptr_t>(
                    scopes[t]->GetService<Scoped>().get());
            gSink.fetch_xor(acc, std::memory_order_relaxed);
        });
        Report("scoped hit (N threads, own scope)", s,
               kOps * static_cast<std::uint64_t>(threads));
    }

    // 5. Singleton cold race: N threads race the first construction.
    {
        double totalSeconds = 0.0;
        int    violations   = 0;
        for (int round = 0; round < kRounds; ++round)
        {
            auto fresh = SKIRNIR_NAMESPACE::ServiceCollection()
                             .AddSingleton<Leaf>()
                             .AddSingleton<Service>()
                             .CreateServiceProvider();
            gLeafCtor  = 0;

            totalSeconds += RunThreads(threads, [&](int) {
                gSink.fetch_xor(reinterpret_cast<std::uintptr_t>(
                                    fresh->GetService<Service>().get()),
                                std::memory_order_relaxed);
            });

            if (gLeafCtor.load() != 1)
                ++violations;
        }
        const double usPerRound = totalSeconds * 1e6 / kRounds;
        std::printf("%-34s %10.1f us/round  (%d threads, %d rounds)\n",
                    "singleton cold race", usPerRound, threads, kRounds);
        std::printf("%-34s %s\n", "  factory ran exactly once",
                    violations == 0 ? "yes" : "NO");
        if (violations != 0)
            std::printf("  VIOLATIONS: %d rounds constructed Leaf != 1 time\n",
                        violations);
    }

    std::printf("\n(sink %llu)\n",
                static_cast<unsigned long long>(gSink.load()));
    return 0;
}
