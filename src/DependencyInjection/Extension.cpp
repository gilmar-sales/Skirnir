#include "Skirnir/DependencyInjection/Extension.hpp"

#include "../Common/NameRegistry.hpp"

namespace SKIRNIR_NAMESPACE
{
    namespace
    {
        detail::NameRegistry<ExtensionId>& ExtensionNames()
        {
            static detail::NameRegistry<ExtensionId> registry;
            return registry;
        }
    } // namespace

    ExtensionId RegisterExtensionName(std::string_view typeName)
    {
        return ExtensionNames().Register(typeName);
    }
} // namespace SKIRNIR_NAMESPACE
