#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

namespace
{
    struct Entity
    {
        int id = 1;
    };

    struct Other
    {
    };

    struct Clock
    {
        int ticks = 5;
    };

    template <typename T>
    struct Repository
    {
        T value {};
    };

    template <typename T>
    struct Service
    {
        explicit Service(skr::Arc<Clock> clock) : clock(std::move(clock)) {}
        skr::Arc<Clock> clock;
    };

    template <typename K, typename V>
    struct Cache
    {
        K key {};
        V val {};
    };

    template <typename T>
    struct Handler
    {
        Handler(skr::Arc<Service<T>>              service,
                skr::Arc<skr::Logger<Handler<T>>> log) :
            service(std::move(service)), log(std::move(log))
        {
        }
        skr::Arc<Service<T>>              service;
        skr::Arc<skr::Logger<Handler<T>>> log;
    };

    template <typename T>
    struct Explicit
    {
        int origin = 0;
    };
} // namespace

TEST(OpenGenericSpec, ClosesAnyArgumentsOnDemand)
{
    skr::ServiceCollection services;
    services.AddTransient<Repository>();
    auto sp = services.CreateServiceProvider();

    auto a = sp->GetService<Repository<Entity>>();
    auto b = sp->GetService<Repository<Other>>();
    auto c = sp->GetService<Repository<Entity>>();

    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_NE(a, c);
    EXPECT_EQ(a->value.id, 1);
}

TEST(OpenGenericSpec, SupportsMultipleTypeParameters)
{
    skr::ServiceCollection services;
    services.AddSingleton<Cache>();
    auto sp = services.CreateServiceProvider();

    auto a = sp->GetService<Cache<int, Entity>>();
    EXPECT_EQ(a, (sp->GetService<Cache<int, Entity>>()));
    auto b = sp->GetService<Cache<int, Other>>();
    EXPECT_NE((void*) a.get(), (void*) b.get());
}

TEST(OpenGenericSpec, SingletonLifetimeIsPerClosedType)
{
    skr::ServiceCollection services;
    services.AddSingleton<Repository>();
    auto sp = services.CreateServiceProvider();

    EXPECT_EQ(sp->GetService<Repository<Entity>>(),
              sp->GetService<Repository<Entity>>());
    EXPECT_NE((void*) sp->GetService<Repository<Entity>>().get(),
              (void*) sp->GetService<Repository<Other>>().get());
}

TEST(OpenGenericSpec, InjectsConstructorDependencies)
{
    skr::ServiceCollection services;
    services.AddSingleton<Clock>();
    services.AddTransient<Service>();
    services.AddTransient<Handler>();
    auto sp = services.CreateServiceProvider();

    auto handler = sp->GetService<Handler<Entity>>();
    ASSERT_NE(handler, nullptr);
    EXPECT_EQ(handler->service->clock->ticks, 5);
    EXPECT_NE(handler->log, nullptr);
}

TEST(OpenGenericSpec, ClosedTypeInjectedIntoRegularService)
{
    struct Consumer
    {
        explicit Consumer(skr::Arc<Repository<Entity>> repo) :
            repo(std::move(repo))
        {
        }
        skr::Arc<Repository<Entity>> repo;
    };

    skr::ServiceCollection services;
    services.AddTransient<Repository>();
    services.AddTransient<Consumer>();
    auto sp = services.CreateServiceProvider();

    EXPECT_NE(sp->GetService<Consumer>()->repo, nullptr);
}

TEST(OpenGenericSpec, ExplicitClosedRegistrationWins)
{
    skr::ServiceCollection services;
    services.AddTransient<Explicit>();
    services.AddSingleton<Explicit<Entity>>(
        skr::MakeArc<Explicit<Entity>>(Explicit<Entity> { 99 }));
    auto sp = services.CreateServiceProvider();

    EXPECT_EQ(sp->GetService<Explicit<Entity>>()->origin, 99);
    EXPECT_EQ(sp->GetService<Explicit<Other>>()->origin, 0);
}

TEST(OpenGenericSpec, ContainsAndTryGetSeeOpenGenerics)
{
    skr::ServiceCollection services;
    EXPECT_FALSE(services.Contains<Repository<Entity>>());
    services.AddTransient<Repository>();
    EXPECT_TRUE(services.Contains<Repository<Entity>>());

    auto sp = services.CreateServiceProvider();
    EXPECT_TRUE(sp->Contains<Repository<Other>>());
    EXPECT_TRUE(sp->TryGetService<Repository<Other>>().has_value());
    EXPECT_EQ(sp->GetServices<Repository<Other>>().size(), 1u);
}

TEST(OpenGenericSpec, UnregisteredTemplateStillFails)
{
    skr::ServiceCollection services;
    auto                   sp = services.CreateServiceProvider();
    EXPECT_FALSE(sp->TryGetService<Repository<Entity>>().has_value());
}

TEST(OpenGenericSpec, LoggerResolvesForAnyType)
{
    skr::ServiceCollection services;
    auto                   sp = services.CreateServiceProvider();
    EXPECT_NE(sp->GetService<skr::Logger<Entity>>(), nullptr);
    EXPECT_NE(sp->GetService<skr::Logger<Other>>(), nullptr);
}

TEST(OpenGenericSpec, ValidateOnBuildIgnoresOpenRegistrations)
{
    skr::ServiceCollection services;
    services.AddSingleton<Repository>();
    auto sp = services.CreateServiceProvider();
    EXPECT_NO_THROW(sp->ValidateOnBuild());
}
