#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

namespace
{
    template <int N>
    class ExtensionN
    {
    };
} // namespace

TEST(ExtensionIdSpec, SameExtensionTypeKeepsItsId)
{
    EXPECT_EQ(skr::GetExtensionId<ExtensionN<0>>(),
              skr::GetExtensionId<ExtensionN<0>>());
}

TEST(ExtensionIdSpec, DifferentExtensionTypesGetDifferentIds)
{
    EXPECT_NE(skr::GetExtensionId<ExtensionN<1>>(),
              skr::GetExtensionId<ExtensionN<2>>());
}

TEST(ExtensionIdSpec, ExtensionRegistrationDoesNotCreateGapsInServiceIds)
{
    // Service ids are dense: the next new service name must get the id right
    // after the previous one, even with extensions registered in between.
    const skr::ServiceId before =
        skr::RegisterTypeName("extension-spec.before");

    (void) skr::GetExtensionId<ExtensionN<10>>();
    (void) skr::GetExtensionId<ExtensionN<11>>();
    (void) skr::GetExtensionId<ExtensionN<12>>();

    EXPECT_EQ(skr::RegisterTypeName("extension-spec.after"), before + 1);
}
