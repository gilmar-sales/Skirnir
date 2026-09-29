#pragma once

#include <string>
#include <typeindex>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/Namespace.hpp"
#include "Skirnir/Json/JsonNamingPolicy.hpp"
#include "Skirnir/Json/JsonValue.hpp"

namespace SKIRNIR_NAMESPACE
{
    class IJsonConverter;

    /**
     * @brief Number handling, mirroring JsonNumberHandling in .NET.
     *
     * Strict: numbers only bind from JSON numbers (plus lossless int
     *         widening). Strings never coerce to numbers.
     * AllowNumbersFromStrings: quoted "42" / "1.5" also bind to numeric
     *         fields (useful for env vars / InMemory sources).
     */
    enum class JsonNumberHandling
    {
        Strict,
        AllowNumbersFromStrings,
    };

    /**
     * @brief Options controlling JSON (de)serialization, mirroring
     *        System.Text.Json.JsonSerializerOptions.
     *
     * Passed by const-ref to Bind/TryGet/Serialize entry points.
     * Extend behavior by:
     *  - setting namingPolicy / propertyNameCaseInsensitive,
     *  - adding a custom IJsonConverter to converters,
     *  - toggling writeIndented / numberHandling.
     */
    struct JsonSerializerOptions
    {
        JsonNamingPolicy   namingPolicy                 = JsonNamingPolicy::None;
        bool               propertyNameCaseInsensitive  = false;
        bool               writeIndented                = false;
        JsonNumberHandling numberHandling               = JsonNumberHandling::Strict;
        bool               allowMissingMembers          = true;
        bool               coerceFlatBooleans           = true;
        bool               coerceFlatNumbers            = true;

        std::vector<Arc<IJsonConverter>> converters;

        void AddConverter(Arc<IJsonConverter> converter)
        {
            if (converter)
                converters.push_back(std::move(converter));
        }
    };
} // namespace SKIRNIR_NAMESPACE
