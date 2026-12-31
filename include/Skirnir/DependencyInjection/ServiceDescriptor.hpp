#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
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
        /// Names the cached instance. Registrations sharing a slot share the
        /// instance; see @ref ServiceDefinitionMap::Register.
        ServiceId instanceSlot = 0;
    };

    /// Registrations, guarded for concurrent resolution. See
    /// @ref Guarded.
    class ServiceDefinitionMap
        : public Guarded<std::multimap<ServiceId, ServiceDefinition>>
    {
      public:
        using DefinitionList = std::vector<const ServiceDefinition*>;

        /// The first definition of each id that has been resolved. A later
        /// @c Add* never changes which one is first.
        mutable PublishedTable<ServiceDefinition> firstDefinitions;

        /// Adds a definition of @p id. Does not lock: callers that register
        /// during resolution already hold @c mutex.
        void Register(ServiceId id, ServiceDefinition definition)
        {
            definition.instanceSlot =
                definition.key.empty()
                    ? id
                    : RegisterTypeName(
                          "keyed:" + std::to_string(id) + ':' + definition.key);
            insert({ id, std::move(definition) });
            ForgetDefinitionList(id);
        }

        /**
         * @brief Every definition of @p id, in registration order.
         *
         * The list is an immutable snapshot, read without locking. It stays
         * alive as long as the map, so a factory may register more services
         * while it is being iterated.
         */
        const DefinitionList& DefinitionsOf(ServiceId id)
        {
            if (const DefinitionList* published = mPublishedLists.Load(id))
                return *published;

            std::unique_lock       write(mutex);
            const DefinitionList*& current = mCurrentLists[id];
            if (!current)
            {
                auto list  = std::make_unique<DefinitionList>();
                auto range = equal_range(id);
                for (auto it = range.first; it != range.second; ++it)
                    list->push_back(&it->second);

                current = mLists.emplace_back(std::move(list)).get();
                mPublishedLists.Publish(id, current);
            }
            return *current;
        }

        /// Makes the next @c DefinitionsOf of @p id take a new snapshot. Must
        /// run under @c mutex once the provider exists.
        void ForgetDefinitionList(ServiceId id)
        {
            mPublishedLists.Withdraw(id);
            mCurrentLists.erase(id);
        }

      private:
        std::map<ServiceId, const DefinitionList*>   mCurrentLists;
        std::vector<std::unique_ptr<DefinitionList>> mLists;
        PublishedTable<DefinitionList>               mPublishedLists;
    };
} // namespace SKIRNIR_NAMESPACE
