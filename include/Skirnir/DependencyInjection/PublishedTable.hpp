#pragma once

#include <array>
#include <atomic>
#include <cstddef>

#include "Skirnir/DependencyInjection/ServiceId.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Lock-free @c ServiceId to pointer lookup in front of a locked map.
     *
     * The table owns nothing it points to. A miss only means "ask the map":
     * ids at or beyond @c kCapacity are never stored.
     *
     * @c Publish and @c Withdraw must run under the lock of the backing map,
     * so that an erased entry cannot be published again. Concurrent
     * @c Publish calls under a shared lock are allowed.
     *
     * Pages are never moved or freed before the table is destroyed, so readers
     * need no reclamation scheme.
     */
    template <typename TValue>
    class PublishedTable
    {
      public:
        static constexpr std::size_t kPageSize  = 64;
        static constexpr std::size_t kPageCount = 64;
        static constexpr std::size_t kCapacity  = kPageSize * kPageCount;

        PublishedTable()                                 = default;
        PublishedTable(const PublishedTable&)            = delete;
        PublishedTable& operator=(const PublishedTable&) = delete;

        ~PublishedTable()
        {
            for (auto& page : mPages)
                delete page.load(std::memory_order_relaxed);
        }

        const TValue* Load(ServiceId id) const noexcept
        {
            if (id >= kCapacity)
                return nullptr;

            const Page* page =
                mPages[id / kPageSize].load(std::memory_order_acquire);
            if (!page)
                return nullptr;

            return (*page)[id % kPageSize].load(std::memory_order_acquire);
        }

        void Publish(ServiceId id, const TValue* value)
        {
            if (id >= kCapacity)
                return;

            auto& slot = mPages[id / kPageSize];
            Page* page = slot.load(std::memory_order_acquire);
            if (!page)
            {
                Page* created = new Page {};
                if (slot.compare_exchange_strong(
                        page, created, std::memory_order_acq_rel))
                    page = created;
                else
                    delete created;
            }

            (*page)[id % kPageSize].store(value, std::memory_order_release);
        }

        void Withdraw(ServiceId id) noexcept
        {
            if (id >= kCapacity)
                return;

            if (Page* page =
                    mPages[id / kPageSize].load(std::memory_order_acquire))
                (*page)[id % kPageSize].store(nullptr,
                                              std::memory_order_release);
        }

      private:
        using Page = std::array<std::atomic<const TValue*>, kPageSize>;

        std::array<std::atomic<Page*>, kPageCount> mPages {};
    };
} // namespace SKIRNIR_NAMESPACE
