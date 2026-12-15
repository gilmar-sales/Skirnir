#pragma once

#include <cstdint>

// Entry points of the probe module (SkirnirProbe.dll / libSkirnirProbe.so).
// Each one runs Skirnir code from inside the module, so comparing its result
// with the executable's own result shows whether the two share state.

#if defined(_WIN32)
    #if defined(SKIRNIR_PROBE_BUILDING)
        #define PROBE_API __declspec(dllexport)
    #else
        #define PROBE_API __declspec(dllimport)
    #endif
#else
    #define PROBE_API __attribute__((visibility("default")))
#endif

extern "C"
{
    PROBE_API std::uint64_t ProbeServiceId();
    PROBE_API std::uint64_t ProbeOpenGenericId();
    PROBE_API std::uint64_t ProbeExtensionId();
    PROBE_API std::uint64_t ProbeRegisterTypeName(const char* name);

    /// Resolves ProbeService from a root ServiceProvider* (passed as void*).
    PROBE_API const void* ProbeResolveService(void* serviceProvider);
}
