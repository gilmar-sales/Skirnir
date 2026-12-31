#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

#include <atomic>
#include <chrono>
#include <optional>
#include <thread>
#include <vector>

namespace concurrency_test
{
    std::atomic<int> gLeafCtor { 0 };
    std::atomic<int> gSlowCtor { 0 };
    std::atomic<int> gScopedCtor { 0 };
    std::atomic<int> gKeyedCtor { 0 };
    std::atomic<int> gRepoCtor { 0 };

    // Sleeps widen the race window so concurrent misses really overlap.
    inline void Dwell()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    struct Leaf
    {
        Leaf() { gLeafCtor++; }
    };

    struct Slow
    {
        Slow()
        {
            gSlowCtor++;
            Dwell();
        }
    };

    // Resolves other singletons from its own constructor, which exercises
    // re-entrant creation on the same cache.
    struct Mid
    {
        explicit Mid(skr::Arc<Leaf> leaf) : leaf(std::move(leaf)) {}
        skr::Arc<Leaf> leaf;
    };

    struct Top
    {
        Top(skr::Arc<Mid> mid, skr::Arc<Slow> slow) :
            mid(std::move(mid)), slow(std::move(slow))
        {
        }
        skr::Arc<Mid>  mid;
        skr::Arc<Slow> slow;
    };

    struct Scoped
    {
        Scoped()
        {
            gScopedCtor++;
            Dwell();
        }
    };

    struct IHandler
    {
        virtual ~IHandler() = default;
    };

    struct KeyedHandler : IHandler
    {
        KeyedHandler()
        {
            gKeyedCtor++;
            Dwell();
        }
    };

    // Open generic: the first resolution of each closed type closes it.
    template <typename T>
    struct Repo
    {
        Repo() { gRepoCtor++; }
        T value {};
    };

    constexpr int kThreads    = 8;
    constexpr int kIterations = 5;

    // Runs `body(t)` on kThreads threads released at the same instant.
    template <typename TBody>
    void RunConcurrently(TBody&& body)
    {
        std::atomic<bool>        go { false };
        std::vector<std::thread> threads;
        threads.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t)
        {
            threads.emplace_back([&, t] {
                while (!go.load(std::memory_order_acquire))
                    std::this_thread::yield();
                body(t);
            });
        }
        go.store(true, std::memory_order_release);
        for (auto& thread : threads)
            thread.join();
    }
} // namespace concurrency_test

TEST(ConcurrencySpec, SingletonIsConstructedOnceUnderContention)
{
    using namespace concurrency_test;
    for (int i = 0; i < kIterations; ++i)
    {
        gLeafCtor = 0;
        gSlowCtor = 0;
        auto root = skr::ServiceCollection()
                        .AddSingleton<Leaf>()
                        .AddSingleton<Mid>()
                        .AddSingleton<Top>()
                        .AddSingleton<Slow>()
                        .CreateServiceProvider();

        std::vector<skr::Arc<Slow>> slows(kThreads);
        std::vector<skr::Arc<Top>>  tops(kThreads);
        RunConcurrently([&](int t) {
            slows[t] = root->GetService<Slow>();
            tops[t]  = root->GetService<Top>();
        });

        EXPECT_EQ(gSlowCtor.load(), 1);
        EXPECT_EQ(gLeafCtor.load(), 1);
        for (int t = 1; t < kThreads; ++t)
        {
            EXPECT_EQ(slows[t].get(), slows[0].get());
            EXPECT_EQ(tops[t].get(), tops[0].get());
        }
    }
}

TEST(ConcurrencySpec, ScopedIsConstructedOncePerScope)
{
    using namespace concurrency_test;
    gScopedCtor = 0;
    auto root =
        skr::ServiceCollection().AddScoped<Scoped>().CreateServiceProvider();
    auto scopeA = root->CreateServiceScope()->GetServiceProvider();
    auto scopeB = root->CreateServiceScope()->GetServiceProvider();

    std::vector<skr::Arc<Scoped>> a(kThreads);
    std::vector<skr::Arc<Scoped>> b(kThreads);
    RunConcurrently([&](int t) {
        a[t] = scopeA->GetService<Scoped>();
        b[t] = scopeB->GetService<Scoped>();
    });

    EXPECT_EQ(gScopedCtor.load(), 2);
    for (int t = 1; t < kThreads; ++t)
    {
        EXPECT_EQ(a[t].get(), a[0].get());
        EXPECT_EQ(b[t].get(), b[0].get());
    }
    EXPECT_NE(a[0].get(), b[0].get());
}

TEST(ConcurrencySpec, KeyedSingletonIsConstructedOnceUnderContention)
{
    using namespace concurrency_test;
    gKeyedCtor = 0;
    auto root  = skr::ServiceCollection()
                     .AddKeyedSingleton<IHandler, KeyedHandler>("a")
                     .CreateServiceProvider();

    std::vector<std::optional<skr::Arc<IHandler>>> got(kThreads);
    RunConcurrently([&](int t) {
        got[t] = root->TryGetKeyedService<IHandler>("a");
    });

    EXPECT_EQ(gKeyedCtor.load(), 1);
    for (int t = 0; t < kThreads; ++t)
    {
        ASSERT_TRUE(got[t].has_value());
        EXPECT_EQ(got[t]->get(), got[0]->get());
    }
}

TEST(ConcurrencySpec, OpenGenericIsClosedOnceUnderContention)
{
    using namespace concurrency_test;
    gRepoCtor = 0;
    auto root =
        skr::ServiceCollection().AddSingleton<Repo>().CreateServiceProvider();

    std::vector<skr::Arc<Repo<int>>> got(kThreads);
    RunConcurrently([&](int t) { got[t] = root->GetService<Repo<int>>(); });

    EXPECT_EQ(gRepoCtor.load(), 1);
    for (int t = 1; t < kThreads; ++t)
        EXPECT_EQ(got[t].get(), got[0].get());
}
