#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

namespace published_lookup_test
{
    struct IStore
    {
        virtual ~IStore() = default;
    };

    struct MemoryStore : IStore
    {
    };

    struct DiskStore : IStore
    {
    };

    struct Session
    {
    };
} // namespace published_lookup_test

using namespace published_lookup_test;

TEST(PublishedLookupSpec, FirstRegistrationWinsOverACachedLaterOne)
{
    auto sp = skr::ServiceCollection()
                  .AddTransient<IStore, MemoryStore>()
                  .AddSingleton<IStore, DiskStore>()
                  .CreateServiceProvider();

    sp->GetServices<IStore>();

    EXPECT_NE(sp->GetService<IStore>(), sp->GetService<IStore>());
}

TEST(PublishedLookupSpec, LiveScopeSeesTheRegistrationAddedAfterRemove)
{
    auto sp =
        skr::ServiceCollection().AddScoped<Session>().CreateServiceProvider();
    auto scope    = sp->CreateServiceScope();
    auto provider = scope->GetServiceProvider();

    skr::WeakArc<Session> removed = provider->GetService<Session>();
    provider->GetService<Session>();

    ASSERT_TRUE(sp->Remove<Session>());
    EXPECT_TRUE(removed.expired());
    EXPECT_FALSE(provider->TryGetService<Session>().has_value());

    sp->AddScoped<Session>();
    EXPECT_TRUE(provider->GetService<Session>());
}

TEST(PublishedLookupSpec, NullFactoryResultKeepsFailing)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<Session>([](skr::ServiceProvider&) {
                      return skr::Arc<Session> {};
                  })
                  .CreateServiceProvider();

    EXPECT_THROW(sp->GetService<Session>(), std::runtime_error);
    EXPECT_THROW(sp->GetService<Session>(), std::runtime_error);
    EXPECT_FALSE(sp->TryGetService<Session>().has_value());
}

TEST(PublishedLookupSpec, IdsBeyondCapacityAreNotStored)
{
    using Table = skr::PublishedTable<int>;

    Table     table;
    const int value = 7;

    table.Publish(Table::kCapacity - 1, &value);
    table.Publish(Table::kCapacity, &value);

    EXPECT_EQ(table.Load(Table::kCapacity - 1), &value);
    EXPECT_EQ(table.Load(Table::kCapacity), nullptr);

    table.Withdraw(Table::kCapacity - 1);
    EXPECT_EQ(table.Load(Table::kCapacity - 1), nullptr);
}
