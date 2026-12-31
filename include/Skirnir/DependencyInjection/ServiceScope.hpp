#pragma once

#include "Skirnir/Export.hpp"

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/DependencyInjection/ServiceDescriptor.hpp"
#include "Skirnir/DependencyInjection/ServiceProvider.hpp"

namespace SKIRNIR_NAMESPACE
{

    class SKR_API ServiceScope
    {
      public:
        /**
         * @brief Constructs a service scope.
         *
         * @param serviceDefinitionMap Map of service definitions
         * @param singletonsCache      Cache for singleton instances
         * @param scopeCacheRegistry   Registry of live scoped caches
         * @param scopeCache           This scope's instance cache
         */
        ServiceScope(const Arc<ServiceDefinitionMap>& serviceDefinitionMap,
                     const Arc<InstanceCache>&        singletonsCache,
                     const Arc<ScopeCacheRegistry>&   scopeCacheRegistry,
                     const Arc<InstanceCache>&        scopeCache);

        /**
         * @brief Gets the ServiceProvider for this scope.
         *
         * @return The scoped service provider
         */
        Arc<skr::ServiceProvider> GetServiceProvider() const
        {
            return mServiceProvider;
        };

      private:
        Arc<skr::ServiceProvider> mServiceProvider;
        Arc<ServiceDefinitionMap> mServiceDefinitionMap;
        Arc<InstanceCache>        mSingletonsCache;
        Arc<InstanceCache>        mScopeCache;
        Arc<ScopeCacheRegistry>   mScopeCacheRegistry;
    };

} // namespace SKIRNIR_NAMESPACE
