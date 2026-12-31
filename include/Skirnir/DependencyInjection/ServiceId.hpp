#pragma once

#include <string>
#include <string_view>

#include "Skirnir/Common/Namespace.hpp"
#include "Skirnir/Common/Reflection.hpp"
#include "Skirnir/Export.hpp"

namespace SKIRNIR_NAMESPACE
{
    using ServiceId = unsigned long;

    /**
     * @brief Maps a stable type name to a dense @c ServiceId (0..N-1).
     *
     * The same name always yields the same id for the lifetime of the
     * process, which keeps @c GetServiceId consistent across static libs
     * and DSOs (unlike a per-TU counter / static local).
     *
     * The registry lives in the Skirnir library itself. In a shared build
     * every module (executable, Freya.dll, plugins) must call this single
     * exported definition; a copy per module would hand out different ids
     * for the same type.
     */
    SKR_API ServiceId RegisterTypeName(std::string_view typeName);

    template <typename T>
    auto GetServiceId() -> ServiceId
    {
        static const ServiceId id = RegisterTypeName(refl::type_name<T>());
        return id;
    }

    /**
     * @brief Id of an open generic registration (`Logger`, not `Logger<T>`).
     *
     * @c GetOpenGenericId<Logger> and @c GetOpenGenericIdOf<Logger<Foo>>
     * yield the same id, which is how a closed type finds the open
     * registration it was born from.
     */
    template <template <typename...> class TOpen>
    auto GetOpenGenericId() -> ServiceId
    {
        static const ServiceId id = RegisterTypeName(
            std::string("open:").append(refl::template_name<TOpen>()));
        return id;
    }

    template <typename TClosed>
    auto GetOpenGenericIdOf() -> ServiceId
    {
        static const ServiceId id = RegisterTypeName(
            std::string("open:").append(refl::template_name_of<TClosed>()));
        return id;
    }
} // namespace SKIRNIR_NAMESPACE
