#pragma once

/**
 * @file Export.hpp
 * @brief Symbol visibility for Skirnir.
 *
 * - @c SKIRNIR_STATIC        : static build; @c SKR_API expands to nothing.
 * - @c SKIRNIR_BUILDING_DLL  : defined only while compiling the Skirnir
 *                              shared library itself; exports on Windows.
 * - (neither)                : consumer of the shared library; imports on
 *                              Windows.
 * - non-Windows              : default ELF visibility.
 *
 * Mark a type or function @c SKR_API when its definition lives in a @c .cpp
 * file and it is reached from code outside the library, or when it holds
 * process-wide state that must exist exactly once.
 */

#if defined(SKIRNIR_STATIC)
    #define SKR_API
#elif defined(_WIN32)
    #if defined(SKIRNIR_BUILDING_DLL)
        #define SKR_API __declspec(dllexport)
    #else
        #define SKR_API __declspec(dllimport)
    #endif
#else
    #define SKR_API __attribute__((visibility("default")))
#endif
