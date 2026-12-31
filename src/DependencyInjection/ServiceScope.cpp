#include "Skirnir/DependencyInjection/ServiceScope.hpp"
#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/DependencyInjection/ServiceProvider.hpp"

namespace SKIRNIR_NAMESPACE
{

    ServiceScope::ServiceScope(
        const Arc<ServiceDefinitionMap>&    serviceDefinitionMap,
        const Arc<InstanceCache>&           singletonsCache,
        const Arc<ScopeCacheRegistry>&      scopeCacheRegistry,
        const Arc<InstanceCache>&           scopeCache,
        const Arc<Logger<ServiceProvider>>& logger) :
        mServiceProvider(MakeArc<ServiceProvider>(
            serviceDefinitionMap, singletonsCache, scopeCache,
            scopeCacheRegistry, true, logger))
    {
    }

} // namespace SKIRNIR_NAMESPACE
