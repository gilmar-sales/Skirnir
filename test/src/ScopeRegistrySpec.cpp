#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

#include <thread>
#include <vector>

namespace scope_registry_test
{
    struct Session
    {
    };

    skr::Arc<skr::ServiceProvider> MakeProvider()
    {
        return skr::ServiceCollection()
            .AddScoped<Session>()
            .CreateServiceProvider();
    }
} // namespace scope_registry_test

using namespace scope_registry_test;

TEST(ScopeRegistrySpec, RemoveReachesAProviderThatOutlivesItsScope)
{
    auto sp       = MakeProvider();
    auto provider = sp->CreateServiceScope()->GetServiceProvider();

    skr::WeakArc<Session> session = provider->GetService<Session>();

    ASSERT_TRUE(sp->Remove<Session>());
    EXPECT_TRUE(session.expired());
}

TEST(ScopeRegistrySpec, RemoveReachesEveryScopeStillAliveAfterOthersDied)
{
    constexpr int kScopes = 200;

    auto sp = MakeProvider();

    std::vector<skr::Arc<skr::ServiceScope>> scopes;
    for (int index = 0; index < kScopes; ++index)
        scopes.push_back(sp->CreateServiceScope());

    for (int index = 0; index < kScopes; index += 2)
        scopes[index].reset();

    for (int index = 0; index < kScopes; index += 4)
        scopes[index] = sp->CreateServiceScope();

    std::vector<skr::WeakArc<Session>> sessions;
    for (const auto& scope : scopes)
    {
        if (scope)
            sessions.push_back(
                scope->GetServiceProvider()->GetService<Session>());
    }

    ASSERT_TRUE(sp->Remove<Session>());

    for (const auto& session : sessions)
        EXPECT_TRUE(session.expired());
}

TEST(ScopeRegistrySpec, ScopesAreCreatedAndDestroyedConcurrently)
{
    constexpr int kThreads    = 8;
    constexpr int kIterations = 500;

    auto sp = MakeProvider();

    std::vector<std::thread> threads;
    for (int thread = 0; thread < kThreads; ++thread)
    {
        threads.emplace_back([sp] {
            std::vector<skr::Arc<skr::ServiceScope>> held;
            for (int iteration = 0; iteration < kIterations; ++iteration)
            {
                auto scope = sp->CreateServiceScope();
                EXPECT_TRUE(
                    scope->GetServiceProvider()->GetService<Session>());
                if (iteration % 7 == 0)
                    held.push_back(std::move(scope));
            }
        });
    }
    for (auto& thread : threads)
        thread.join();

    EXPECT_TRUE(sp->Remove<Session>());
}
