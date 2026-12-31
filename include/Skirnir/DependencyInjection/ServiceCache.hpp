#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/RwSpinLock.hpp"
#include "Skirnir/DependencyInjection/PublishedTable.hpp"
#include "Skirnir/DependencyInjection/ServiceId.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief A map whose contents are guarded by @c mutex.
     *
     * Readers take a shared lock and writers an exclusive one. The lock is
     * held only around container access, never while a factory runs.
     */
    template <typename TMap>
    struct Guarded : TMap
    {
        mutable RwSpinLock mutex;
    };

    using KeyedServiceId = std::pair<ServiceId, std::string>;

    /**
     * @brief The instances constructed by one provider: the singletons, or the
     *        scoped services of one scope.
     *
     * @c mutex guards the map structures. It is held only around container
     * access, never while a factory runs. Unkeyed instances are also
     * published for lock-free reads through @c Published.
     *
     * @c creation serializes factory execution, so each instance is
     * constructed exactly once. It is recursive because a factory resolves its
     * own dependencies through the same cache, and it covers keyed and unkeyed
     * instances alike so that the two cannot be locked in opposite orders.
     *
     * Lock order: @c creation may be held while acquiring @c mutex of this or
     * another cache, never the reverse.
     */
    class InstanceCache
    {
      public:
        std::optional<Arc<void>> Find(ServiceId id) const
        {
            return FindIn(mServices, id);
        }

        std::optional<Arc<void>> Find(const KeyedServiceId& id) const
        {
            return FindIn(mKeyedServices, id);
        }

        /// The unkeyed instance of @p id if already constructed, without
        /// locking. The pointer is valid until @c Extract of the same id.
        const Arc<void>* Published(ServiceId id) const noexcept
        {
            return mPublished.Load(id);
        }

        template <typename TCreate>
        Arc<void> GetOrCreate(ServiceId id, TCreate&& create)
        {
            return GetOrCreateIn(mServices, id, create);
        }

        template <typename TCreate>
        Arc<void> GetOrCreate(const KeyedServiceId& id, TCreate&& create)
        {
            return GetOrCreateIn(mKeyedServices, id, create);
        }

        /// Moves every instance of @p id into @p out, so that the caller can
        /// destroy them once no lock is held.
        void Extract(ServiceId id, std::vector<Arc<void>>& out)
        {
            std::unique_lock write(mMutex);

            mPublished.Withdraw(id);

            if (auto node = mServices.extract(id))
                out.push_back(std::move(node.mapped()));

            std::erase_if(mKeyedServices, [&](auto& entry) {
                if (entry.first.first != id)
                    return false;
                out.push_back(std::move(entry.second));
                return true;
            });
        }

        std::recursive_mutex& CreationMutex() { return mCreation; }

      private:
        template <typename TMap, typename TKey>
        std::optional<Arc<void>> FindIn(const TMap& map, const TKey& key) const
        {
            std::shared_lock read(mMutex);
            if (auto it = map.find(key); it != map.end())
                return it->second;
            return std::nullopt;
        }

        template <typename TMap, typename TKey, typename TCreate>
        Arc<void> GetOrCreateIn(TMap& map, const TKey& key, TCreate&& create)
        {
            if (auto hit = FindIn(map, key))
                return std::move(*hit);

            std::lock_guard creation(mCreation);

            if (auto hit = FindIn(map, key))
                return std::move(*hit);

            // Runs without mMutex held, so the factory can resolve other
            // entries of this cache.
            Arc<void> created = create();

            std::unique_lock write(mMutex);
            const auto entry = map.try_emplace(key, std::move(created)).first;
            if constexpr (std::is_same_v<TKey, ServiceId>)
                mPublished.Publish(key, &entry->second);
            return entry->second;
        }

        mutable RwSpinLock                  mMutex;
        std::recursive_mutex                mCreation;
        std::map<ServiceId, Arc<void>>      mServices;
        std::map<KeyedServiceId, Arc<void>> mKeyedServices;
        PublishedTable<Arc<void>>           mPublished;
    };

    /**
     * @brief Tracks live scoped-instance caches so @c Remove can evict
     *        entries from scopes that outlive a late-unregistered service.
     */
    struct ScopeCacheRegistry
    {
        void Track(const Arc<InstanceCache>& cache)
        {
            std::lock_guard lock(mutex);
            std::erase_if(caches, [](const WeakArc<InstanceCache>& weak) {
                return weak.expired();
            });
            caches.push_back(cache);
        }

        void EraseService(ServiceId id, std::vector<Arc<void>>& doomed)
        {
            std::vector<Arc<InstanceCache>> live;
            {
                std::lock_guard lock(mutex);
                std::erase_if(
                    caches, [&live](const WeakArc<InstanceCache>& weak) {
                        if (auto cache = weak.lock())
                        {
                            live.push_back(std::move(cache));
                            return false;
                        }
                        return true;
                    });
            }

            for (auto& cache : live)
            {
                cache->Extract(id, doomed);
            }
        }

        std::mutex                          mutex;
        std::vector<WeakArc<InstanceCache>> caches;
    };
} // namespace SKIRNIR_NAMESPACE
