#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

namespace keyed_scoped_test
{
    struct ICache
    {
        virtual ~ICache()        = default;
        virtual int Tier() const = 0;
    };

    struct FastCache : ICache
    {
        int Tier() const override { return 1; }
    };

    struct SlowCache : ICache
    {
        int Tier() const override { return 2; }
    };

    skr::Arc<skr::ServiceProvider> MakeProvider()
    {
        return skr::ServiceCollection()
            .AddKeyedScoped<ICache, FastCache>("fast")
            .AddKeyedScoped<ICache, SlowCache>("slow")
            .CreateServiceProvider();
    }
} // namespace keyed_scoped_test

using namespace keyed_scoped_test;

TEST(KeyedScopedSpec, EachKeyResolvesItsOwnImplementation)
{
    auto sp       = MakeProvider();
    auto scope    = sp->CreateServiceScope();
    auto provider = scope->GetServiceProvider();

    auto fast = provider->GetKeyedService<ICache>("fast");
    auto slow = provider->GetKeyedService<ICache>("slow");

    EXPECT_EQ(fast->Tier(), 1);
    EXPECT_EQ(slow->Tier(), 2);
    EXPECT_EQ(provider->GetKeyedService<ICache>("fast"), fast);
    EXPECT_EQ(provider->GetKeyedService<ICache>("slow"), slow);
}

TEST(KeyedScopedSpec, InstancesAreNotSharedBetweenScopes)
{
    auto sp     = MakeProvider();
    auto first  = sp->CreateServiceScope();
    auto second = sp->CreateServiceScope();

    EXPECT_NE(first->GetServiceProvider()->GetKeyedService<ICache>("fast"),
              second->GetServiceProvider()->GetKeyedService<ICache>("fast"));
}

TEST(KeyedScopedSpec, RemoveEvictsKeyedInstancesFromLiveScopes)
{
    auto sp       = MakeProvider();
    auto scope    = sp->CreateServiceScope();
    auto provider = scope->GetServiceProvider();

    skr::WeakArc<ICache> fast = provider->GetKeyedService<ICache>("fast");

    EXPECT_TRUE(sp->Remove<ICache>());
    EXPECT_TRUE(fast.expired());
}
