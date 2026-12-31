#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/DependencyInjection/ServiceScope.hpp"
#include "Skirnir/DependencyInjection/ServiceProvider.hpp"

namespace SKIRNIR_NAMESPACE
{

    ServiceScope::ServiceScope(
        const Arc<ServiceDefinitionMap>& serviceDefinitionMap,
        const Arc<InstanceCache>&        singletonsCache,
        const Arc<ScopeCacheRegistry>&   scopeCacheRegistry,
        const Arc<InstanceCache>&        scopeCache) :
        mServiceDefinitionMap(serviceDefinitionMap),
        mSingletonsCache(singletonsCache), mScopeCache(scopeCache),
        mScopeCacheRegistry(scopeCacheRegistry)
    {
        mServiceProvider = MakeArc<ServiceProvider>(
            mServiceDefinitionMap,
            mSingletonsCache,
            mScopeCache,
            mScopeCacheRegistry,
            true);
    }

} // namespace SKIRNIR_NAMESPACE
