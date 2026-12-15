#include "ProbeApi.hpp"
#include "ProbeTypes.hpp"

#include <Skirnir/Skirnir.hpp>

extern "C"
{
    PROBE_API std::uint64_t ProbeServiceId()
    {
        return skr::GetServiceId<ProbeService>();
    }

    PROBE_API std::uint64_t ProbeOpenGenericId()
    {
        return skr::GetOpenGenericId<ProbeRepository>();
    }

    PROBE_API std::uint64_t ProbeExtensionId()
    {
        return skr::GetExtensionId<ProbeExtension>();
    }

    PROBE_API std::uint64_t ProbeRegisterTypeName(const char* name)
    {
        return skr::RegisterTypeName(name);
    }

    PROBE_API const void* ProbeResolveService(void* serviceProvider)
    {
        auto* provider = static_cast<skr::ServiceProvider*>(serviceProvider);
        return provider->GetService<ProbeService>().get();
    }
}
