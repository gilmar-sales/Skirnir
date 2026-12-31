#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace circular_test
{
    struct SelfReferencing
    {
        explicit SelfReferencing(skr::Arc<SelfReferencing>) {}
    };

    struct Second;

    struct First
    {
        explicit First(skr::Arc<Second>) {}
    };

    struct Second
    {
        explicit Second(skr::Arc<First>) {}
    };

    struct ThroughVector
    {
        explicit ThroughVector(std::vector<skr::Arc<ThroughVector>>) {}
    };

    struct ThroughOptional
    {
        explicit ThroughOptional(std::optional<skr::Arc<ThroughOptional>>) {}
    };

    inline constexpr char kSelfKey[] = "self";

    struct ThroughKeyed
    {
        explicit ThroughKeyed(skr::Keyed<ThroughKeyed, kSelfKey>) {}
    };

    struct ThroughFactory
    {
    };

    struct Shared
    {
    };

    struct Left
    {
        explicit Left(skr::Arc<Shared>) {}
    };

    struct Right
    {
        explicit Right(skr::Arc<Shared>) {}
    };

    struct Diamond
    {
        Diamond(skr::Arc<Left>, skr::Arc<Right>) {}
    };

    class IGreeter
    {
      public:
        virtual ~IGreeter()               = default;
        virtual std::string Greet() const = 0;
    };

    inline constexpr char kPlainKey[] = "plain";

    class PlainGreeter : public IGreeter
    {
      public:
        std::string Greet() const override { return "hello"; }
    };

    class LoudGreeter : public IGreeter
    {
      public:
        explicit LoudGreeter(skr::Keyed<IGreeter, kPlainKey> inner) :
            mInner(inner.ptr)
        {
        }

        std::string Greet() const override { return mInner->Greet() + "!"; }

      private:
        skr::Arc<IGreeter> mInner;
    };

    template <typename TService>
    void ExpectCircularDependency(skr::ServiceProvider& provider)
    {
        try
        {
            provider.GetService<TService>();
            FAIL() << "expected a circular dependency error";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_NE(std::string(error.what()).find("Circular dependency"),
                      std::string::npos)
                << error.what();
        }
    }
} // namespace circular_test

using namespace circular_test;

TEST(CircularDependencySpec, ConcreteSingletonCycleThrows)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<First>()
                  .AddSingleton<Second>()
                  .CreateServiceProvider();

    ExpectCircularDependency<First>(*sp);
}

TEST(CircularDependencySpec, ConcreteTransientSelfCycleThrows)
{
    auto sp = skr::ServiceCollection()
                  .AddTransient<SelfReferencing>()
                  .CreateServiceProvider();

    ExpectCircularDependency<SelfReferencing>(*sp);
}

TEST(CircularDependencySpec, ConcreteScopedCycleThrows)
{
    auto sp    = skr::ServiceCollection()
                     .AddScoped<First>()
                     .AddScoped<Second>()
                     .CreateServiceProvider();
    auto scope = sp->CreateServiceScope();

    ExpectCircularDependency<First>(*scope->GetServiceProvider());
}

TEST(CircularDependencySpec, CycleThroughVectorThrows)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<ThroughVector>()
                  .CreateServiceProvider();

    ExpectCircularDependency<ThroughVector>(*sp);
}

TEST(CircularDependencySpec, CycleThroughOptionalThrows)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<ThroughOptional>()
                  .CreateServiceProvider();

    ExpectCircularDependency<ThroughOptional>(*sp);
}

TEST(CircularDependencySpec, CycleThroughKeyedThrows)
{
    auto sp = skr::ServiceCollection()
                  .AddKeyedSingleton<ThroughKeyed, ThroughKeyed>(kSelfKey)
                  .CreateServiceProvider();

    ExpectCircularDependency<ThroughKeyed>(*sp);
}

TEST(CircularDependencySpec, CycleThroughCustomFactoryThrows)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<ThroughFactory>([](skr::ServiceProvider& self) {
                      return self.GetService<ThroughFactory>();
                  })
                  .CreateServiceProvider();

    ExpectCircularDependency<ThroughFactory>(*sp);
}

TEST(CircularDependencySpec, DetectionIsRepeatableAfterFailure)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<First>()
                  .AddSingleton<Second>()
                  .AddSingleton<Shared>()
                  .CreateServiceProvider();

    ExpectCircularDependency<First>(*sp);
    ExpectCircularDependency<First>(*sp);
    EXPECT_TRUE(sp->GetService<Shared>());
}

TEST(CircularDependencySpec, ValidateOnBuildReportsConcreteCycle)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<First>()
                  .AddSingleton<Second>()
                  .CreateServiceProvider();

    EXPECT_THROW(sp->ValidateOnBuild(), std::runtime_error);
}

TEST(CircularDependencySpec, SharedDependencyIsNotACycle)
{
    auto sp = skr::ServiceCollection()
                  .AddTransient<Shared>()
                  .AddTransient<Left>()
                  .AddTransient<Right>()
                  .AddTransient<Diamond>()
                  .CreateServiceProvider();

    EXPECT_TRUE(sp->GetService<Diamond>());
}

TEST(CircularDependencySpec, DecoratingAnotherRegistrationIsNotACycle)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<IGreeter, LoudGreeter>()
                  .AddKeyedSingleton<IGreeter, PlainGreeter>(kPlainKey)
                  .CreateServiceProvider();

    EXPECT_EQ(sp->GetService<IGreeter>()->Greet(), "hello!");
}
