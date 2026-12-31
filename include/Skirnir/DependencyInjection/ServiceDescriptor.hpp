#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/LifeTime.hpp"
#include "Skirnir/DependencyInjection/PublishedTable.hpp"
#include "Skirnir/DependencyInjection/ServiceCache.hpp"
#include "Skirnir/DependencyInjection/ServiceId.hpp"

namespace SKIRNIR_NAMESPACE
{
    class ServiceCollection;
    class ServiceProvider;
    class ServiceScope;

    using ServiceFactory = std::function<Arc<void>(ServiceProvider&)>;

    struct ServiceDefinition
    {
        ServiceFactory         factory  = nullptr;
        LifeTime               lifetime = LifeTime::Transient;
        std::string            key;
        std::vector<ServiceId> ctorDeps;
        bool                   openGeneric = false;
    };

    /// Registrations, guarded for concurrent resolution. See
    /// @ref Guarded.
    struct ServiceDefinitionMap
        : Guarded<std::multimap<ServiceId, ServiceDefinition>>
    {
        /// The first definition of each id that has been resolved. A later
        /// @c Add* never changes which one is first.
        mutable PublishedTable<ServiceDefinition> firstDefinitions;
    };
} // namespace SKIRNIR_NAMESPACE
