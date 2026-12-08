#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/RwSpinLock.hpp"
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

    /**
     * @brief A cache of constructed instances.
     *
     * @c mutex guards the map structure. @c creation serializes factory
     * execution, so each instance is constructed exactly once. It is
     * recursive because a factory resolves its own dependencies through the
     * same cache.
     *
     * Lock order: @c creation may be held while acquiring @c mutex of this
     * or another cache, never the reverse.
     */
    template <typename TMap>
    struct GuardedCache : Guarded<TMap>
    {
        mutable std::recursive_mutex creation;
    };

    using ServicesCache = GuardedCache<std::map<ServiceId, Arc<void>>>;
    using KeyedServicesCache =
        GuardedCache<std::map<std::pair<ServiceId, std::string>, Arc<void>>>;

    /// Looks up @p key under a shared lock. Readers do not block each other.
    template <typename TCache, typename TKey>
    std::optional<Arc<void>> FindCached(const TCache& cache, const TKey& key)
    {
        std::shared_lock read(cache.mutex);
        if (auto it = cache.find(key); it != cache.end())
            return it->second;
        return std::nullopt;
    }

    /**
     * @brief Returns the cached instance for @p key, constructing it with
     *        @p create on a miss.
     *
     * Double-checked:
     *  1. Shared-lock lookup. Hits return without taking an exclusive lock.
     *  2. On a miss, take @c creation and look again, since another thread
     *     may have constructed the instance meanwhile.
     *  3. Run @p create without @c mutex held, so the factory can resolve
     *     other entries of the same cache.
     *  4. Publish under an exclusive lock. Creation is serialized, so the
     *     key cannot appear in between and the insert always succeeds.
     */
    template <typename TCache, typename TKey, typename TCreate>
    Arc<void> GetOrCreateCached(TCache& cache, const TKey& key,
                                TCreate&& create)
    {
        if (auto hit = FindCached(cache, key))
            return *hit;

        std::lock_guard creation(cache.creation);

        if (auto hit = FindCached(cache, key))
            return *hit;

        Arc<void> created = create();

        std::unique_lock write(cache.mutex);
        return cache.try_emplace(key, std::move(created)).first->second;
    }

    /**
     * @brief Tracks live scoped-instance caches so @c Remove can evict
     *        entries from scopes that outlive a late-unregistered service.
     */
    struct ScopeCacheRegistry
    {
        void Track(const Arc<ServicesCache>& cache)
        {
            std::lock_guard lock(mutex);
            std::erase_if(caches, [](const WeakArc<ServicesCache>& weak) {
                return weak.expired();
            });
            caches.push_back(cache);
        }

        /// Erases @p id from every live tracked cache. Call with no cache
        /// lock held, since this takes each cache's lock.
        void EraseService(ServiceId id)
        {
            std::lock_guard lock(mutex);
            std::erase_if(caches, [id](WeakArc<ServicesCache>& weak) {
                if (auto cache = weak.lock())
                {
                    std::unique_lock write(cache->mutex);
                    cache->erase(id);
                    return false;
                }
                return true;
            });
        }

        std::mutex                          mutex;
        std::vector<WeakArc<ServicesCache>> caches;
    };
} // namespace SKIRNIR_NAMESPACE
