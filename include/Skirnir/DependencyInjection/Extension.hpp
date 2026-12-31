#pragma once

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/Namespace.hpp"
#include "Skirnir/DependencyInjection/ServiceCollection.hpp"
#include "Skirnir/DependencyInjection/ServiceId.hpp"
#include "Skirnir/Export.hpp"

#include <string_view>

namespace SKIRNIR_NAMESPACE
{
    using ExtensionId = unsigned long;

    /**
     * @brief Maps a type name to a dense @c ExtensionId (0..N-1).
     *
     * Separate from the @c ServiceId space: the two id spaces never share a
     * counter, so registering extensions does not leave gaps in service ids.
     * Same process-wide guarantees as @c RegisterTypeName.
     */
    SKR_API ExtensionId RegisterExtensionName(std::string_view typeName);

    /**
     * @brief Id of extension type @c T, unique across all modules.
     *
     * Goes through the process-wide registry. A per-image static counter
     * would make two modules number their extensions from 0 and report
     * different extensions as the same one.
     */
    template <typename T>
    auto GetExtensionId() -> ExtensionId
    {
        static const ExtensionId id =
            RegisterExtensionName(refl::type_name<T>());

        return id;
    }

    class ApplicationBuilder;

    class IExtension
    {
      public:
        virtual ~IExtension() = default;

      protected:
        friend class ApplicationBuilder;

        virtual void Attach(ApplicationBuilder& applicationBuilder) {};
        virtual void ConfigureServices(ServiceCollection& services) {};
        virtual void UseServices(ServiceProvider& serviceProvider) {};
    };

} // namespace SKIRNIR_NAMESPACE
