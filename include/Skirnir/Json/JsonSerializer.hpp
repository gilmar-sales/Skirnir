#pragma once

#include <charconv>
#include <cstdio>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/Namespace.hpp"
#include "Skirnir/Json/JsonConverter.hpp"
#include "Skirnir/Json/JsonSerializerOptions.hpp"
#include "Skirnir/Json/JsonValue.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Backend used to parse raw JSON text into an owned JsonValue.
     *
     * Implement this interface to swap simdjson for another parser
     * (e.g. nlohmann, glaze). Serialization (JsonValue -> string) is
     * backend-independent and honors JsonSerializerOptions::writeIndented.
     */
    class IJsonBackend
    {
      public:
        virtual ~IJsonBackend() = default;

        virtual Arc<JsonValue> Parse(std::string_view json,
                                     std::string_view what) const = 0;
    };

    class SimdjsonBackend final : public IJsonBackend
    {
      public:
        Arc<JsonValue> Parse(std::string_view json,
                             std::string_view what) const override;
    };

    /**
     * @brief Static facade mirroring System.Text.Json.JsonSerializer.
     *
     * Centralizes parsing, stringifying, and typed conversion so callers
     * never touch simdjson directly. Behavior is driven by
     * JsonSerializerOptions; extension is via JsonConverter<T>
     * specializations or options.converters.
     */
    class JsonSerializer
    {
      public:
        static Arc<IJsonBackend> DefaultBackend();
        static void              SetDefaultBackend(Arc<IJsonBackend> backend);

        static Arc<JsonValue> Parse(
            std::string_view json,
            std::string_view what = "JSON",
            const Arc<IJsonBackend>& backend = Arc<IJsonBackend>());

        static std::string Serialize(
            const Arc<JsonValue>&      value,
            const JsonSerializerOptions& options = JsonSerializerOptions {});

        static void AppendEscaped(std::string& out, std::string_view s);

        static std::string EscapeToString(std::string_view s);

        template <typename T>
        static bool TryConvert(const JsonValue&          json,
                               T&                        out,
                               const JsonSerializerOptions& options =
                                   JsonSerializerOptions {},
                               std::string*              error = nullptr)
        {
            // Runtime converters (options.converters) win over the
            // compile-time JsonConverter<T> specialization, mirroring
            // JsonSerializerOptions.Converters precedence in .NET.
            if (auto* rt = json_detail::FindRuntimeConverter(
                    options, std::type_index(typeid(T))))
            {
                std::string err;
                T           tmp {};
                // The stored converter must be a JsonConverterBase<T>;
                // dynamic_cast is safe because TargetType matched.
                auto* typed =
                    dynamic_cast<const JsonConverterBase<T>*>(rt);
                if (typed == nullptr)
                {
                    if (error)
                        *error = "converter type mismatch";
                    return false;
                }
                if (!typed->TryReadTyped(json, tmp, options, err))
                {
                    if (error)
                        *error = err;
                    return false;
                }
                out = std::move(tmp);
                return true;
            }
            return json_detail::ConvertJson<T>(json, out, options, error);
        }

        template <typename T>
        static T Deserialize(std::string_view          json,
                             const JsonSerializerOptions& options =
                                 JsonSerializerOptions {},
                             std::string_view          what = "JSON")
        {
            auto doc = Parse(json, what);
            T    out {};
            std::string err;
            if (!TryConvert(*doc, out, options, &err))
                throw std::runtime_error("Skirnir: failed to deserialize " +
                                         std::string(what) + ": " + err);
            return out;
        }

        template <typename T>
        static std::string SerializeValue(
            const T&                  value,
            const JsonSerializerOptions& options = JsonSerializerOptions {})
        {
            JsonValue tmp = JsonValue::Null();
            std::string err;
            // Reuse TryConvert path in reverse via JsonConverter<T>::Write.
            // Runtime converters first.
            if (auto* rt = json_detail::FindRuntimeConverter(
                    options, std::type_index(typeid(T))))
            {
                if (auto* typed =
                        dynamic_cast<const JsonConverterBase<T>*>(rt))
                {
                    typed->WriteTyped(value, tmp, options);
                    return Serialize(MakeArc<JsonValue>(std::move(tmp)),
                                     options);
                }
            }
            JsonConverter<T>::Write(value, tmp, options);
            (void)err;
            return Serialize(MakeArc<JsonValue>(std::move(tmp)), options);
        }
    };
} // namespace SKIRNIR_NAMESPACE
