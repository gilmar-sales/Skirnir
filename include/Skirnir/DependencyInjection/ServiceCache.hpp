#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <map>
#include <mutex>
#include <optional>
#include <shared_mutex>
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

    class InstanceCache;

    /**
     * @brief Tracks live scoped-instance caches so @c Remove can evict entries
     *        from scopes that outlive a late-unregistered service.
     *
     * A cache occupies one slot from @c Occupy until it releases it on
     * destruction, and released slots are reused, so both cost the same
     * however many scopes are alive. The slots are split into shards so that
     * threads creating scopes rarely share a lock.
     */
    class ScopeCacheRegistry
    {
      public:
        struct Slot
        {
            std::size_t shard = 0;
            std::size_t index = 0;
        };

        Slot Occupy(const WeakArc<InstanceCache>& cache)
        {
            const std::size_t shardIndex = ShardOfThisThread();
            Shard&            shard      = mShards[shardIndex];

            std::lock_guard lock(shard.mutex);

            if (!shard.released.empty())
            {
                const std::size_t index = shard.released.back();
                shard.released.pop_back();
                shard.slots[index] = cache;
                return { shardIndex, index };
            }

            shard.slots.push_back(cache);
            // Release runs in a destructor, so it must never allocate.
            shard.released.reserve(shard.slots.capacity());
            return { shardIndex, shard.slots.size() - 1 };
        }

        void Release(Slot slot) noexcept
        {
            Shard& shard = mShards[slot.shard];

            std::lock_guard lock(shard.mutex);
            shard.slots[slot.index].reset();
            shard.released.push_back(slot.index);
        }

        void EraseService(ServiceId id, std::vector<Arc<void>>& doomed);

      private:
        static constexpr std::size_t kShardCount = 16;

        struct alignas(64) Shard
        {
            std::mutex                          mutex;
            std::vector<WeakArc<InstanceCache>> slots;
            std::vector<std::size_t>            released;
        };

        static std::size_t ShardOfThisThread() noexcept
        {
            static std::atomic<std::size_t> nextThread { 0 };
            thread_local const std::size_t  shard =
                nextThread.fetch_add(1, std::memory_order_relaxed) %
                kShardCount;
            return shard;
        }

        std::array<Shard, kShardCount> mShards;
    };

    /**
     * @brief The instances constructed by one provider: the singletons, or the
     *        scoped services of one scope.
     *
     * @c mutex guards the map structures. It is held only around container
     * access, never while a factory runs. Instances are also published for
     * lock-free reads through @c Published.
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
        InstanceCache() = default;

        ~InstanceCache()
        {
            if (mRegistry)
                mRegistry->Release(mSlot);
        }

        /// Makes @c Remove reach @p cache for as long as it is alive.
        static void Track(const Arc<InstanceCache>&      cache,
                          const Arc<ScopeCacheRegistry>& registry)
        {
            cache->mSlot     = registry->Occupy(cache);
            cache->mRegistry = registry;
        }

        /// The instance in @p slot if already constructed, without locking.
        /// The pointer is valid until @c Extract of the owning service.
        const Arc<void>* Published(ServiceId slot) const noexcept
        {
            return mPublished.Load(slot);
        }

        template <typename TCreate>
        Arc<void> GetOrCreate(ServiceId id, ServiceId slot, TCreate&& create)
        {
            const InstanceKey key { id, slot };
            if (auto hit = Find(key))
                return std::move(*hit);

            std::lock_guard creation(mCreation);

            if (auto hit = Find(key))
                return std::move(*hit);

            // Runs without mMutex held, so the factory can resolve other
            // entries of this cache.
            Arc<void> created = create();

            std::unique_lock write(mMutex);
            const auto       entry =
                mInstances.try_emplace(key, std::move(created)).first;
            mPublished.Publish(slot, &entry->second);
            return entry->second;
        }

        /// Moves every instance of @p id into @p out, so that the caller can
        /// destroy them once no lock is held.
        void Extract(ServiceId id, std::vector<Arc<void>>& out)
        {
            std::unique_lock write(mMutex);

            auto it = mInstances.lower_bound({ id, 0 });
            while (it != mInstances.end() && it->first.first == id)
            {
                mPublished.Withdraw(it->first.second);
                out.push_back(std::move(it->second));
                it = mInstances.erase(it);
            }
        }

        std::recursive_mutex& CreationMutex() { return mCreation; }

      private:
        using InstanceKey = std::pair<ServiceId, ServiceId>;

        std::optional<Arc<void>> Find(const InstanceKey& key) const
        {
            std::shared_lock read(mMutex);
            if (auto it = mInstances.find(key); it != mInstances.end())
                return it->second;
            return std::nullopt;
        }

        mutable RwSpinLock               mMutex;
        std::recursive_mutex             mCreation;
        std::map<InstanceKey, Arc<void>> mInstances;
        PublishedTable<Arc<void>>        mPublished;
        Arc<ScopeCacheRegistry>          mRegistry;
        ScopeCacheRegistry::Slot         mSlot;
    };

    inline void ScopeCacheRegistry::EraseService(ServiceId               id,
                                                 std::vector<Arc<void>>& doomed)
    {
        // Outlives the shard locks: dropping the last reference to a cache
        // takes one of them again.
        std::vector<Arc<InstanceCache>> live;

        for (Shard& shard : mShards)
        {
            std::lock_guard lock(shard.mutex);
            for (const auto& slot : shard.slots)
            {
                if (auto cache = slot.lock())
                    live.push_back(std::move(cache));
            }
        }

        for (auto& cache : live)
            cache->Extract(id, doomed);
    }
} // namespace SKIRNIR_NAMESPACE
