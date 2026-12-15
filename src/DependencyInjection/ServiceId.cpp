#include "Skirnir/DependencyInjection/ServiceId.hpp"

#include "../Common/NameRegistry.hpp"

namespace SKIRNIR_NAMESPACE
{
    namespace
    {
        detail::NameRegistry<ServiceId>& ServiceNames()
        {
            static detail::NameRegistry<ServiceId> registry;
            return registry;
        }
    } // namespace

    ServiceId RegisterTypeName(std::string_view typeName)
    {
        return ServiceNames().Register(typeName);
    }
} // namespace SKIRNIR_NAMESPACE
