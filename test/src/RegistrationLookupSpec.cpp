#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

namespace registration_lookup_test
{
    struct IFilter
    {
        virtual ~IFilter() = default;
    };

    struct FirstFilter : IFilter
    {
    };

    struct SecondFilter : IFilter
    {
    };
} // namespace registration_lookup_test

using namespace registration_lookup_test;

TEST(RegistrationLookupSpec, LateRegistrationIsSeenAfterAnEarlierEnumeration)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<IFilter, FirstFilter>()
                  .CreateServiceProvider();

    EXPECT_EQ(sp->GetServices<IFilter>().size(), 1u);
    EXPECT_FALSE(sp->TryGetKeyedService<IFilter>("late").has_value());

    sp->AddTransient<IFilter, SecondFilter>();

    EXPECT_EQ(sp->GetServices<IFilter>().size(), 2u);
}

TEST(RegistrationLookupSpec, FactoryMayRegisterWhileServicesAreEnumerated)
{
    auto sp = skr::ServiceCollection().CreateServiceProvider();
    sp->AddTransient<IFilter>(
        [](skr::ServiceProvider& provider) -> skr::Arc<void> {
            provider.AddTransient<IFilter, SecondFilter>();
            return skr::Arc<IFilter>(skr::MakeArc<FirstFilter>());
        });
    sp->AddTransient<IFilter, FirstFilter>();

    EXPECT_EQ(sp->GetServices<IFilter>().size(), 2u);
    EXPECT_EQ(sp->GetServices<IFilter>().size(), 3u);
}

TEST(RegistrationLookupSpec, RegistrationsSharingAKeyShareTheSingleton)
{
    auto sp = skr::ServiceCollection()
                  .AddKeyedSingleton<IFilter, FirstFilter>("shared")
                  .AddKeyedSingleton<IFilter, SecondFilter>("shared")
                  .CreateServiceProvider();

    EXPECT_EQ(sp->GetServices<IFilter>().size(), 1u);
}

TEST(RegistrationLookupSpec, KeyedAndUnkeyedInstancesStayDistinct)
{
    auto sp = skr::ServiceCollection()
                  .AddSingleton<IFilter, FirstFilter>()
                  .AddKeyedSingleton<IFilter, SecondFilter>("second")
                  .CreateServiceProvider();

    auto unkeyed = sp->GetService<IFilter>();
    auto keyed   = sp->GetKeyedService<IFilter>("second");

    EXPECT_NE(unkeyed, keyed);
    EXPECT_EQ(sp->GetService<IFilter>(), unkeyed);
    EXPECT_EQ(sp->GetKeyedService<IFilter>("second"), keyed);
}

TEST(RegistrationLookupSpec, KeyedRegistrationCanBeReplacedAfterRemove)
{
    auto sp = skr::ServiceCollection()
                  .AddKeyedSingleton<IFilter, FirstFilter>("filter")
                  .CreateServiceProvider();

    skr::WeakArc<IFilter> original = sp->GetKeyedService<IFilter>("filter");

    ASSERT_TRUE(sp->Remove<IFilter>());
    EXPECT_TRUE(original.expired());
    EXPECT_FALSE(sp->TryGetKeyedService<IFilter>("filter").has_value());
    EXPECT_TRUE(sp->GetServices<IFilter>().empty());
}
