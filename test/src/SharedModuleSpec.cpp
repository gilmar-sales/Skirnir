#include <Skirnir/Skirnir.hpp>

#include "probe/ProbeApi.hpp"
#include "probe/ProbeTypes.hpp"
#include "gtest/gtest.h"

#include <string>

// Built only for the shared-library configuration (see test/CMakeLists.txt).
// Each check runs the same Skirnir call in the executable and in the probe
// module and requires the same answer. A per-module copy of any process-wide
// state fails here.

namespace
{
    class ExeOnlyExtension
    {
    };

    class ProbeApp : public skr::IApplication
    {
      public:
        explicit ProbeApp(
            const skr::Arc<skr::ServiceProvider>& rootServiceProvider) :
            IApplication(rootServiceProvider)
        {
        }

        void Run() override {}
    };
} // namespace

TEST(SharedModuleSpec, RegisterTypeNameReturnsSameIdInBothModules)
{
    const std::string name = "shared-module-spec.name";

    EXPECT_EQ(skr::RegisterTypeName(name), ProbeRegisterTypeName(name.c_str()));
}

TEST(SharedModuleSpec, IdsAgreeWhenModulesRegisterNamesInDifferentOrder)
{
    // Ids are dense counters, so two registries that see the same names in
    // the same order can agree by accident. Here the executable registers
    // alpha before beta, and the module asks for beta first. Only one shared
    // registry gives both modules the same answer.
    const skr::ServiceId alpha =
        skr::RegisterTypeName("shared-module-spec.alpha");
    const skr::ServiceId beta =
        skr::RegisterTypeName("shared-module-spec.beta");
    ASSERT_NE(alpha, beta);

    EXPECT_EQ(ProbeRegisterTypeName("shared-module-spec.beta"), beta);
    EXPECT_EQ(ProbeRegisterTypeName("shared-module-spec.alpha"), alpha);
}

TEST(SharedModuleSpec, ServiceIdIsSameInBothModules)
{
    EXPECT_EQ(skr::GetServiceId<ProbeService>(), ProbeServiceId());
}

TEST(SharedModuleSpec, OpenGenericIdIsSameInBothModules)
{
    EXPECT_EQ(skr::GetOpenGenericId<ProbeRepository>(), ProbeOpenGenericId());
}

TEST(SharedModuleSpec, ExtensionIdIsSameInBothModules)
{
    EXPECT_EQ(skr::GetExtensionId<ProbeExtension>(), ProbeExtensionId());
}

TEST(SharedModuleSpec, ExtensionIdsOfDifferentTypesDoNotCollideAcrossModules)
{
    // Per-module counters both start at 0, so this is the collision case.
    EXPECT_NE(skr::GetExtensionId<ExeOnlyExtension>(), ProbeExtensionId());
}

TEST(SharedModuleSpec, ModuleResolvesSingletonRegisteredByExecutable)
{
    auto builder = skr::ApplicationBuilder();
    builder.GetServiceCollection()->AddSingleton<ProbeService>();

    auto app  = builder.Build<ProbeApp>();
    auto root = app->GetRootServiceProvider();

    const void* fromExecutable = root->GetService<ProbeService>().get();
    ASSERT_NE(fromExecutable, nullptr);

    EXPECT_EQ(ProbeResolveService(root.get()), fromExecutable);
}
