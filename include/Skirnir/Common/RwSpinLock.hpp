#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#include "Namespace.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Reader-writer spinlock.
     *
     * Satisfies the requirements of @c std::shared_lock and
     * @c std::unique_lock. Bit 31 of the state holds the writer flag and
     * the low bits count readers.
     *
     * Writers are not prioritized, so a steady stream of readers can delay
     * them. That is acceptable where writes are rare (cold path only).
     */
    class RwSpinLock
    {
      public:
        void lock() noexcept
        {
            for (std::uint32_t spins = 0;; ++spins)
            {
                std::uint32_t expected = 0;
                if (state.compare_exchange_weak(
                        expected, kWriter, std::memory_order_acquire,
                        std::memory_order_relaxed))
                    return;
                Backoff(spins);
            }
        }

        void unlock() noexcept { state.store(0, std::memory_order_release); }

        void lock_shared() noexcept
        {
            for (std::uint32_t spins = 0;; ++spins)
            {
                std::uint32_t current = state.load(std::memory_order_relaxed);
                if (!(current & kWriter) &&
                    state.compare_exchange_weak(
                        current, current + 1, std::memory_order_acquire,
                        std::memory_order_relaxed))
                    return;
                Backoff(spins);
            }
        }

        void unlock_shared() noexcept
        {
            state.fetch_sub(1, std::memory_order_release);
        }

      private:
        static constexpr std::uint32_t kWriter = 1u << 31;

        // Spin briefly, then yield so a waiting thread does not burn a core
        // while the holder is descheduled.
        static void Backoff(std::uint32_t spins) noexcept
        {
            if (spins >= 64)
                std::this_thread::yield();
        }

        std::atomic<std::uint32_t> state { 0 };
    };
} // namespace SKIRNIR_NAMESPACE
