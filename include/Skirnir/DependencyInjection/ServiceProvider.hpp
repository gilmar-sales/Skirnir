#pragma once

#include "Skirnir/Export.hpp"

#include <cstddef>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <shared_mutex>
#include <string_view>
#include <type_traits>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/LifeTime.hpp"
#include "Skirnir/Common/Reflection.hpp"
#include "Skirnir/DependencyInjection/ServiceCache.hpp"
#include "Skirnir/DependencyInjection/ServiceDescriptor.hpp"
#include "Skirnir/DependencyInjection/ServiceId.hpp"
#include "Skirnir/DependencyInjection/ServiceRegistration.hpp"
#include "Skirnir/Logging/Logger.hpp"

namespace SKIRNIR_NAMESPACE
{
    class IApplication;

    /**
     * @brief Resolves services from a @ref ServiceCollection.
     *
     * Supports both single (@ref GetService) and multi (@ref GetServices)
     * registration. For Singletons with multiple registrations, the first
     * registration wins (matching .NET behavior).
     *
     * Resolution is thread-safe. Singleton, keyed-singleton and scoped
     * instances are constructed exactly once per cache, with a lock-free-
     * style fast path for cache hits. Registration (the @c Add* methods) and
     * @ref Remove must not run concurrently with resolution.
     */
    class SKR_API ServiceProvider : public enable_arc_from_this<ServiceProvider>
    {
      public:
        /**
         * @brief Constructs a ServiceProvider.
         *
         * @param serviceDefinitionMap Map of service definitions
         * @param singletonsCache      Cache for singleton instances
         * @param scopedsCache         Cache for scoped instances
         * @param keyedSingletonsCache Cache for keyed singleton instances
         * @param scopeCacheRegistry   Registry of live scoped caches
         * @param isScoped             Whether this provider is for a scope
         */
        explicit ServiceProvider(
            const Arc<ServiceDefinitionMap>& serviceDefinitionMap,
            const Arc<ServicesCache>&        singletonsCache =
                MakeArc<ServicesCache>(),
            const Arc<ServicesCache>& scopedsCache = MakeArc<ServicesCache>(),
            const Arc<KeyedServicesCache>& keyedSingletonsCache =
                MakeArc<KeyedServicesCache>(),
            const Arc<ScopeCacheRegistry>& scopeCacheRegistry =
                MakeArc<ScopeCacheRegistry>(),
            const bool isScoped = false) :
            mIsScoped(isScoped), mServiceDefinitionMap(serviceDefinitionMap),
            mSingletonsCache(singletonsCache), mScopeCache(scopedsCache),
            mKeyedSingletonsCache(keyedSingletonsCache),
            mScopeCacheRegistry(scopeCacheRegistry)
        {
            mLogger = GetService<Logger<ServiceProvider>>();
        };

        /**
         * @brief Resolves a service of the specified type.
         *
         * Throws @c std::runtime_error if the service is not registered.
         * For multi-registered types, returns the first registration.
         */
        template <typename TService>
        Arc<TService> GetService()
        {
            std::set<ServiceDescription> serviceIds;
            auto result = GetServiceImpl<TService>(serviceIds);
            if (!result)
            {
                mLogger->LogFatal("Unable to get unregistered service: '{}'",
                                  refl::type_name<TService>());
            }
            return result;
        }

        /**
         * @brief Resolves a service, returning @c std::nullopt if it is not
         * registered instead of throwing.
         */
        template <typename TService>
        std::optional<Arc<TService>> TryGetService()
        {
            std::set<ServiceDescription> serviceIds;
            auto result = GetServiceImplNoThrow<TService>(serviceIds);
            if (!result)
                return std::nullopt;
            return result;
        }

        /**
         * @brief Resolves the keyed registration of @c T for @c key.
         *
         * Throws if no registration matches. For unkeyed access, prefer
         * @ref GetService.
         */
        template <typename TService>
        Arc<TService> GetKeyedService(std::string_view key)
        {
            auto result = TryGetKeyedService<TService>(key);
            if (!result.has_value())
            {
                mLogger->LogFatal(
                    "Unable to get keyed service: '{}' with key '{}'",
                    refl::type_name<TService>(), key);
            }
            return *result;
        }

        /**
         * @brief Resolves the keyed registration of @c T for @c key, or
         * @c std::nullopt when no such registration exists.
         */
        template <typename TService>
        std::optional<Arc<TService>> TryGetKeyedService(std::string_view key)
        {
            std::set<ServiceDescription> serviceIds;
            EnsureClosedSynced<TService>();

            // Definition pointers are collected under the lock and resolved
            // after it is released, because factories take the lock again.
            for (const ServiceDefinition* def :
                 AllDefinitions(GetServiceId<TService>()))
            {
                if (def->key == key)
                {
                    auto result =
                        GetServiceImplNoThrow<TService>(serviceIds, *def);
                    if (result)
                        return result;
                }
            }
            return std::nullopt;
        }

        /**
         * @brief Resolves all services registered for @p TService.
         *
         * For Singleton/Scoped lifetimes, the same instance is not returned
         * more than once (de-duplicated by pointer). Transient registrations
         * always produce new instances.
         */
        template <typename TService>
        std::vector<Arc<TService>> GetServices()
        {
            std::vector<Arc<TService>> results;
            auto serviceIds = std::set<ServiceDescription>();
            EnsureClosedSynced<TService>();

            std::set<Arc<void>> seen;
            for (const ServiceDefinition* def :
                 AllDefinitions(GetServiceId<TService>()))
            {
                auto service =
                    GetServiceImplNoThrow<TService>(serviceIds, *def);
                if (service && seen.insert(service).second)
                {
                    results.push_back(std::move(service));
                }
            }
            return results;
        }

        /**
         * @brief Checks whether a service type is registered.
         */
        template <typename TService>
        [[nodiscard]] bool Contains() const
        {
            std::shared_lock read(mServiceDefinitionMap->mutex);
            return service_registration::IsRegistered<TService>(
                *mServiceDefinitionMap);
        }

        // ----- Late registration (post-build) --------------------------

        /**
         * @brief Registers a singleton on this provider after build.
         *
         * Mutates the shared definition map so root and live scopes see the
         * new registration. See docs/usage/late-registration.md.
         */
        template <typename TService>
        ServiceProvider& AddSingleton(const ServiceFactory& factory)
        {
            service_registration::AddServiceWithFactory<TService, TService>(
                *mServiceDefinitionMap, LifeTime::Singleton, factory);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(std::is_base_of_v<TContract, TService>)
        ServiceProvider& AddSingleton(const ServiceFactory& factory)
        {
            service_registration::AddServiceWithFactory<TContract, TService>(
                *mServiceDefinitionMap, LifeTime::Singleton, factory);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(
                std::is_base_of_v<TContract, TService> &&
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> > 0)
        ServiceProvider& AddSingleton()
        {
            service_registration::AddServiceWithConstructorArgs<TContract,
                                                                TService>(
                *mServiceDefinitionMap, LifeTime::Singleton);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(
                std::is_base_of_v<TContract, TService> &&
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> == 0)
        ServiceProvider& AddSingleton()
        {
            service_registration::AddService<TContract, TService>(
                *mServiceDefinitionMap, LifeTime::Singleton);
            return *this;
        }

        template <typename TService>
            requires(
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> > 0)
        ServiceProvider& AddSingleton()
        {
            service_registration::AddServiceWithConstructorArgs<TService,
                                                                TService>(
                *mServiceDefinitionMap, LifeTime::Singleton);
            return *this;
        }

        template <typename TService>
        ServiceProvider& AddSingleton()
        {
            service_registration::AddService<TService, TService>(
                *mServiceDefinitionMap, LifeTime::Singleton);
            return *this;
        }

        template <typename TService>
        ServiceProvider& AddSingleton(Arc<TService> element)
        {
            service_registration::AddServiceWithInstance<TService, TService>(
                *mServiceDefinitionMap, std::move(element),
                LifeTime::Singleton);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(not std::is_same_v<TContract, TService> and
                     std::is_base_of_v<TContract, TService>)
        ServiceProvider& AddSingleton(Arc<TService> element)
        {
            service_registration::AddServiceWithInstance<TContract, TService>(
                *mServiceDefinitionMap, std::move(element),
                LifeTime::Singleton);
            return *this;
        }

        template <typename TService>
        ServiceProvider& AddTransient(const ServiceFactory& factory)
        {
            service_registration::AddServiceWithFactory<TService, TService>(
                *mServiceDefinitionMap, LifeTime::Transient, factory);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(std::is_base_of_v<TContract, TService>)
        ServiceProvider& AddTransient(const ServiceFactory& factory)
        {
            service_registration::AddServiceWithFactory<TContract, TService>(
                *mServiceDefinitionMap, LifeTime::Transient, factory);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(
                std::is_base_of_v<TContract, TService> &&
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> == 0)
        ServiceProvider& AddTransient()
        {
            service_registration::AddService<TContract, TService>(
                *mServiceDefinitionMap, LifeTime::Transient);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(
                std::is_base_of_v<TContract, TService> &&
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> > 0)
        ServiceProvider& AddTransient()
        {
            service_registration::AddServiceWithConstructorArgs<TContract,
                                                                TService>(
                *mServiceDefinitionMap, LifeTime::Transient);
            return *this;
        }

        template <typename TService>
            requires(
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> > 0)
        ServiceProvider& AddTransient()
        {
            service_registration::AddServiceWithConstructorArgs<TService,
                                                                TService>(
                *mServiceDefinitionMap, LifeTime::Transient);
            return *this;
        }

        template <typename TService>
            requires(
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> == 0)
        ServiceProvider& AddTransient()
        {
            service_registration::AddService<TService, TService>(
                *mServiceDefinitionMap, LifeTime::Transient);
            return *this;
        }

        template <typename TService>
        ServiceProvider& AddScoped(const ServiceFactory& factory)
        {
            service_registration::AddServiceWithFactory<TService, TService>(
                *mServiceDefinitionMap, LifeTime::Scoped, factory);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(std::is_base_of_v<TContract, TService>)
        ServiceProvider& AddScoped(const ServiceFactory& factory)
        {
            service_registration::AddServiceWithFactory<TContract, TService>(
                *mServiceDefinitionMap, LifeTime::Scoped, factory);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(
                std::is_base_of_v<TContract, TService> &&
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> == 0)
        ServiceProvider& AddScoped()
        {
            service_registration::AddService<TContract, TService>(
                *mServiceDefinitionMap, LifeTime::Scoped);
            return *this;
        }

        template <typename TContract, typename TService>
            requires(
                std::is_base_of_v<TContract, TService> &&
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> > 0)
        ServiceProvider& AddScoped()
        {
            service_registration::AddServiceWithConstructorArgs<
                TContract, TService>(*mServiceDefinitionMap, LifeTime::Scoped);
            return *this;
        }

        template <typename TService>
            requires(
                std::tuple_size_v<refl::first_ctor_params_tuple<TService>> > 0)
        ServiceProvider& AddScoped()
        {
            service_registration::AddServiceWithConstructorArgs<
                TService, TService>(*mServiceDefinitionMap, LifeTime::Scoped);
            return *this;
        }

        template <typename TService>
        ServiceProvider& AddScoped()
        {
            service_registration::AddService<TService, TService>(
                *mServiceDefinitionMap, LifeTime::Scoped);
            return *this;
        }

        /**
         * @brief Late-registers a class template as an open generic.
         * See @ref ServiceCollection::AddSingleton.
         */
        template <template <typename...> class TOpen>
        ServiceProvider& AddSingleton()
        {
            service_registration::AddOpenGeneric<TOpen>(
                *mServiceDefinitionMap, LifeTime::Singleton);
            return *this;
        }

        template <template <typename...> class TOpen>
        ServiceProvider& AddTransient()
        {
            service_registration::AddOpenGeneric<TOpen>(
                *mServiceDefinitionMap, LifeTime::Transient);
            return *this;
        }

        template <template <typename...> class TOpen>
        ServiceProvider& AddScoped()
        {
            service_registration::AddOpenGeneric<TOpen>(
                *mServiceDefinitionMap, LifeTime::Scoped);
            return *this;
        }

        /**
         * @brief Removes every registration of @c TService and evicts that
         *        type from singleton, keyed-singleton, and live scoped caches.
         *
         * Evicted instances are destroyed after every lock is released, so
         * their destructors may resolve services from this provider. Resolution
         * on another thread that races with this call is not coordinated with
         * it.
         *
         * @return @c true if at least one registration was removed.
         */
        template <typename TService>
        bool Remove()
        {
            const ServiceId id = GetServiceId<TService>();

            // Destructors may resolve services from this provider, so values
            // are destroyed only after the locks are released.
            std::vector<ServiceDefinition> removedDefinitions;
            std::vector<Arc<void>>        doomed;

            {
                std::unique_lock write(mServiceDefinitionMap->mutex);
                const auto [first, last] = mServiceDefinitionMap->equal_range(id);
                for (auto it = first; it != last; ++it)
                {
                    removedDefinitions.push_back(std::move(it->second));
                }
                mServiceDefinitionMap->erase(first, last);
            }

            ExtractCachedIf(
                *mSingletonsCache, [id](ServiceId key) { return key == id; },
                doomed);
            ExtractCachedIf(
                *mScopeCache, [id](ServiceId key) { return key == id; },
                doomed);
            ExtractCachedIf(
                *mKeyedSingletonsCache,
                [id](const auto& key) { return key.first == id; }, doomed);

            // Takes each tracked scope cache's lock itself, so no cache lock
            // may be held here.
            mScopeCacheRegistry->EraseService(id, doomed);

            return !removedDefinitions.empty();
        }

        /**
         * @brief Creates a new ServiceScope for scoped service resolution.
         */
        Arc<ServiceScope> CreateServiceScope() const;

        /**
         * @brief Validates the service graph.
         *
         * For every Singleton registration, attempts to construct an
         * instance so missing transitive dependencies and unresolved ctors
         * surface eagerly. Aggregates failures and throws a single
         * @c std::runtime_error listing every missing service.
         *
         * Also detects captive-dependency situations: a Singleton that
         * transitively depends on a Scoped service. Such configurations are
         * almost always a bug (the Scoped instance would live for the entire
         * process lifetime).
         */
        void ValidateOnBuild();

        /**
         * @brief Prints a diagnostic tree of registered services to @p os.
         *
         * Includes lifetime, contract name, registration count, and (when
         * available) the constructor parameter types of each registration.
         */
        void PrintDiagnostics(std::ostream& os) const;

        // ----- Internal resolution ------------------------------------

        /**
         * @brief Internal implementation of service resolution.
         *
         * Throws @c std::runtime_error via @c LogFatal when the service is
         * not registered. Public so that @c Resolve<Arg> in @c Common.hpp
         * can dispatch to it; not intended for direct use by application
         * code.
         */
        template <typename TService>
        Arc<TService> GetServiceImpl(
            std::set<ServiceDescription>& servicesDescriptions)
        {
            if constexpr (std::is_same_v<TService, ServiceProvider>)
                return shared_from_this();

            const auto serviceDescription =
                ServiceDescription { .id   = GetServiceId<TService>(),
                                     .name = refl::type_name<TService>() };

            if (servicesDescriptions.contains(serviceDescription) &&
                !FindCached(*mSingletonsCache, GetServiceId<TService>()))
            {
                mLogger->LogFatal("Circular dependency detected between "
                                  "services: '{}' and '{}'",
                                  refl::type_name<TService>(),
                                  servicesDescriptions.rbegin()->name);
            }

            servicesDescriptions.insert(serviceDescription);

            // Resolve the first registration (for single GetService).
            EnsureClosedSynced<TService>();
            const ServiceDefinition* serviceDefinition =
                FirstDefinition(GetServiceId<TService>());
            if (!serviceDefinition)
            {
                mLogger->LogFatal("Unable to get unregistered service: '{}'",
                                  refl::type_name<TService>());
            }

            return GetServiceImpl<TService>(servicesDescriptions,
                                            *serviceDefinition);
        }

        /**
         * @brief Non-throwing resolution helper. Returns a null Arc on miss
         * (missing registration, or Scoped service requested at the root
         * provider).
         */
        template <typename TService>
        Arc<TService> GetServiceImplNoThrow(
            std::set<ServiceDescription>& servicesDescriptions)
        {
            if constexpr (std::is_same_v<TService, ServiceProvider>)
                return shared_from_this();

            EnsureClosedSynced<TService>();
            const ServiceDefinition* serviceDefinition =
                FirstDefinition(GetServiceId<TService>());
            if (!serviceDefinition)
                return nullptr;
            return GetServiceImplNoThrow<TService>(servicesDescriptions,
                                                   *serviceDefinition);
        }

        template <typename TService>
        Arc<TService> GetServiceImplNoThrow(
            std::set<ServiceDescription>& servicesDescriptions,
            const ServiceDefinition&      serviceDefinition)
        {
            // Scoped at root: treat as "not available" for non-throwing
            // callers (TryGet). The throwing GetService() will surface this
            // as a null and log-fatal.
            if (serviceDefinition.lifetime == LifeTime::Scoped && !mIsScoped)
                return nullptr;

            return GetServiceImpl<TService>(servicesDescriptions,
                                            serviceDefinition);
        }

        template <typename TService>
        Arc<TService> GetServiceImpl(
            std::set<ServiceDescription>& servicesDescriptions,
            const ServiceDefinition&      serviceDefinition)
        {
            switch (serviceDefinition.lifetime)
            {
                case LifeTime::Transient: {
                    auto service =
                        serviceDefinition.factory(*this, servicesDescriptions);
                    ForgetDescription<TService>(servicesDescriptions);
                    return ArcCast<TService>(service);
                }
                case LifeTime::Singleton: {
                    if (!serviceDefinition.key.empty())
                    {
                        // Keyed singleton: cache by (id, key) so distinct
                        // keys produce distinct instances.
                        const auto cacheKey = std::make_pair(
                            GetServiceId<TService>(), serviceDefinition.key);
                        auto service = GetOrCreateCached(
                            *mKeyedSingletonsCache, cacheKey, [&] {
                                return serviceDefinition.factory(
                                    *this, servicesDescriptions);
                            });

                        ForgetDescription<TService>(servicesDescriptions);
                        return ArcCast<TService>(service);
                    }

                    if constexpr (std::is_base_of_v<IApplication, TService>)
                    {
                        // The application is never cached; it is kept in
                        // mApplication. Creation is still serialized so the
                        // weak reference is written safely.
                        std::lock_guard creation(mSingletonsCache->creation);
                        auto            service =
                            serviceDefinition.factory(*this,
                                                      servicesDescriptions);
                        mApplication = ArcCast<IApplication>(service);

                        ForgetDescription<TService>(servicesDescriptions);
                        return ArcCast<TService>(service);
                    }

                    auto service = GetOrCreateCached(
                        *mSingletonsCache, GetServiceId<TService>(), [&] {
                            return serviceDefinition.factory(
                                *this, servicesDescriptions);
                        });

                    ForgetDescription<TService>(servicesDescriptions);
                    return ArcCast<TService>(service);
                }
                case LifeTime::Scoped: {
                    if (!mIsScoped)
                    {
                        mLogger->LogFatal(
                            "Unable to get 'Scoped' {} service into Root "
                            "Service Provider. Create an scope first.",
                            refl::type_name<TService>());
                    }

                    auto service = GetOrCreateCached(
                        *mScopeCache, GetServiceId<TService>(), [&] {
                            return serviceDefinition.factory(
                                *this, servicesDescriptions);
                        });

                    ForgetDescription<TService>(servicesDescriptions);
                    return ArcCast<TService>(service);
                }
            }

            return nullptr;
        }

        friend class ServiceCollection;

      private:
        /// Removes @p TService from the in-flight set of a resolution.
        template <typename TService>
        static void ForgetDescription(
            std::set<ServiceDescription>& servicesDescriptions)
        {
            servicesDescriptions.erase(ServiceDescription {
                .id   = GetServiceId<TService>(),
                .name = refl::type_name<TService>() });
        }

        /**
         * @brief Closes the open generic behind @p TService once, if needed.
         *
         * Double-checked like the caches. The common case (nothing to close)
         * takes only a shared lock. The exclusive lock is taken only when the
         * definition must be inserted, and @c EnsureClosed re-checks under it.
         * Non-template types compile to nothing.
         */
        template <typename TService>
        void EnsureClosedSynced()
        {
            if constexpr (service_registration::ClosableOpenGeneric<TService>)
            {
                const ServiceId id     = GetServiceId<TService>();
                const ServiceId openId = GetOpenGenericIdOf<TService>();
                {
                    std::shared_lock read(mServiceDefinitionMap->mutex);
                    if (mServiceDefinitionMap->contains(id) ||
                        !mServiceDefinitionMap->contains(openId))
                        return;
                }
                std::unique_lock write(mServiceDefinitionMap->mutex);
                service_registration::EnsureClosed<TService>(
                    *mServiceDefinitionMap);
            }
        }

        /// First definition registered for @p id, or @c nullptr. The pointer
        /// stays valid across inserts (multimap nodes are stable) but not
        /// across @ref Remove.
        const ServiceDefinition* FirstDefinition(ServiceId id) const
        {
            std::shared_lock read(mServiceDefinitionMap->mutex);
            auto             range = mServiceDefinitionMap->equal_range(id);
            if (range.first == range.second)
                return nullptr;
            return &range.first->second;
        }

        /// Every definition registered for @p id, as stable pointers. The
        /// lock is released on return, so the caller may resolve them while
        /// factories take the lock again.
        std::vector<const ServiceDefinition*> AllDefinitions(ServiceId id) const
        {
            std::shared_lock read(mServiceDefinitionMap->mutex);
            std::vector<const ServiceDefinition*> defs;
            auto range = mServiceDefinitionMap->equal_range(id);
            for (auto it = range.first; it != range.second; ++it)
                defs.push_back(&it->second);
            return defs;
        }

        bool mIsScoped;

        Arc<Logger<ServiceProvider>> mLogger;
        Arc<ServiceDefinitionMap>    mServiceDefinitionMap;
        Arc<ServicesCache>           mSingletonsCache;
        Arc<ServicesCache>           mScopeCache;
        Arc<KeyedServicesCache>      mKeyedSingletonsCache;
        Arc<ScopeCacheRegistry>      mScopeCacheRegistry;
        WeakArc<IApplication>        mApplication;
    };

} // namespace SKIRNIR_NAMESPACE
