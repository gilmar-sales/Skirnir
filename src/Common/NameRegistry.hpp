#pragma once

#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace SKIRNIR_NAMESPACE::detail
{
    /**
     * @brief Thread-safe name -> dense id registry (0..N-1).
     *
     * Internal to the library. Each instance is its own id space; the same
     * name always yields the same id within one instance. Instances must be
     * function-local statics inside the library so that every module reaches
     * the same one.
     */
    template <typename TId>
    class NameRegistry
    {
      public:
        TId Register(std::string_view name)
        {
            std::lock_guard lock(mMutex);

            const auto [it, inserted] =
                mIds.try_emplace(std::string(name), mNext);
            if (inserted)
            {
                ++mNext;
            }

            return it->second;
        }

      private:
        std::mutex                           mMutex;
        std::unordered_map<std::string, TId> mIds;
        TId                                  mNext = 0;
    };
} // namespace SKIRNIR_NAMESPACE::detail
