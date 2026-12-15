#include "Skirnir/DependencyInjection/ServiceId.hpp"
#include "Skirnir/DependencyInjection/Extension.hpp"

#include <mutex>
#include <string>
#include <unordered_map>

namespace SKIRNIR_NAMESPACE
{
    namespace
    {
        /// Dense name -> id registry. Each instance has its own id space.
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
            std::mutex                         mMutex;
            std::unordered_map<std::string, TId> mIds;
            TId                                mNext = 0;
        };

        NameRegistry<ServiceId>& ServiceNames()
        {
            static NameRegistry<ServiceId> registry;
            return registry;
        }

        NameRegistry<ExtensionId>& ExtensionNames()
        {
            static NameRegistry<ExtensionId> registry;
            return registry;
        }
    } // namespace

    ServiceId RegisterTypeName(std::string_view typeName)
    {
        return ServiceNames().Register(typeName);
    }

    ExtensionId RegisterExtensionName(std::string_view typeName)
    {
        return ExtensionNames().Register(typeName);
    }
} // namespace SKIRNIR_NAMESPACE
