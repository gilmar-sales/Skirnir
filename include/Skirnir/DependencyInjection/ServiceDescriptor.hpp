#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/LifeTime.hpp"
#include "Skirnir/DependencyInjection/ServiceCache.hpp"
#include "Skirnir/DependencyInjection/ServiceId.hpp"

namespace SKIRNIR_NAMESPACE
{
    class ServiceCollection;
    class ServiceProvider;
    class ServiceScope;

    using ServiceFactory = std::function<Arc<void>(ServiceProvider&)>;

    struct ServiceDescription
    {
        ServiceId        id;
        std::string_view name;

        bool operator<(const ServiceDescription& other) const
        {
            return id < other.id;
        }

        bool operator==(const ServiceDescription& other) const
        {
            return id == other.id;
        }

        bool operator!=(const ServiceDescription& other) const
        {
            return id != other.id;
        }
    };

    using InternalServiceFactory = std::function<Arc<void>(
        ServiceProvider&, std::set<ServiceDescription>&)>;

    struct ServiceDefinition
    {
        std::function<Arc<void>(
            ServiceProvider&, std::set<ServiceDescription>&)>
                               factory  = nullptr;
        LifeTime               lifetime = LifeTime::Transient;
        std::string            key;
        std::vector<ServiceId> ctorDeps;
        bool                   openGeneric = false;
    };

    /// Registrations, guarded for concurrent resolution. See
    /// @ref Guarded.
    using ServiceDefinitionMap =
        Guarded<std::multimap<ServiceId, ServiceDefinition>>;
} // namespace SKIRNIR_NAMESPACE
