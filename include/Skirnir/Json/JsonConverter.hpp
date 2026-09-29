#pragma once

#include <charconv>
#include <cstdint>
#include <limits>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <vector>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/Namespace.hpp"
#include "Skirnir/Json/JsonNamingPolicy.hpp"
#include "Skirnir/Json/JsonSerializerOptions.hpp"
#include "Skirnir/Json/JsonValue.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Runtime (type-erased) JSON converter, mirroring
     *        System.Text.Json.Serialization.JsonConverter.
     *
     * For compile-time extension, specialize skr::JsonConverter<T>
     * (see below). For runtime registration (options.converters),
     * derive from JsonConverterBase<T> and call
     * options.AddConverter(MakeArc<MyConverter>()).
     */
    class IJsonConverter
    {
      public:
        virtual ~IJsonConverter() = default;

        virtual std::type_index TargetType() const noexcept = 0;

        virtual bool TryRead(const JsonValue&          json,
                             void*                     out,
                             const JsonSerializerOptions& options,
                             std::string&              error) const = 0;

        virtual void Write(const void*               in,
                           JsonValue&                json,
                           const JsonSerializerOptions& options) const = 0;
    };

    template <typename T>
    class JsonConverterBase : public IJsonConverter
    {
      public:
        std::type_index TargetType() const noexcept override
        {
            return std::type_index(typeid(T));
        }

        bool TryRead(const JsonValue&          json,
                     void*                     out,
                     const JsonSerializerOptions& options,
                     std::string&              error) const override
        {
            return TryReadTyped(json, *static_cast<T*>(out), options,
                                error);
        }

        void Write(const void*               in,
                   JsonValue&                json,
                   const JsonSerializerOptions& options) const override
        {
            WriteTyped(*static_cast<const T*>(in), json, options);
        }

        virtual bool TryReadTyped(const JsonValue&          json,
                                  T&                        out,
                                  const JsonSerializerOptions& options,
                                  std::string&              error) const = 0;

        virtual void WriteTyped(const T&                  value,
                                JsonValue&                json,
                                const JsonSerializerOptions& options) const = 0;
    };

    /**
     * @brief Compile-time converter customization point.
     *
     * Specialize for your type to control binding without touching
     * the library:
     *
     *   template <>
     *   struct skr::JsonConverter<MyType> {
     *     static bool TryRead(const skr::JsonValue&, MyType&,
     *                         const skr::JsonSerializerOptions&,
     *                         std::string* err);
     *     static void Write(const MyType&, skr::JsonValue&,
     *                       const skr::JsonSerializerOptions&);
     *   };
     *
     * The primary template handles bool / integrals / double /
     * std::string / std::vector<std::string> / reflected structs.
     */
    template <typename T>
    struct JsonConverter;

    namespace json_detail
    {
        template <typename T>
        struct is_vector_of_string : std::false_type
        {
        };

        template <typename A>
        struct is_vector_of_string<std::vector<std::string, A>>
            : std::true_type
        {
        };

        template <typename T>
        inline constexpr bool is_vector_of_string_v =
            is_vector_of_string<std::remove_cvref_t<T>>::value;

        inline const IJsonConverter* FindRuntimeConverter(
            const JsonSerializerOptions& options, std::type_index ti)
        {
            for (auto& c : options.converters)
            {
                if (c && c->TargetType() == ti)
                    return c.get();
            }
            return nullptr;
        }

        inline bool ParseNumberFromString(std::string_view s, int64_t& out)
        {
            if (s.empty())
                return false;
            // Strict: optional sign + digits only (no whitespace, no hex).
            size_t i = 0;
            bool   neg = false;
            if (s[i] == '+' || s[i] == '-')
            {
                neg = (s[i] == '-');
                if (++i == s.size())
                    return false;
            }
            if (i == s.size())
                return false;
            uint64_t acc = 0;
            for (; i < s.size(); ++i)
            {
                const unsigned char c = static_cast<unsigned char>(s[i]);
                if (c < '0' || c > '9')
                    return false;
                const uint64_t d = static_cast<uint64_t>(c - '0');
                if (acc > (UINT64_MAX - d) / 10)
                    return false;
                acc = acc * 10 + d;
            }
            if (!neg)
            {
                if (acc > static_cast<uint64_t>(INT64_MAX))
                    return false;
                out = static_cast<int64_t>(acc);
            }
            else
            {
                if (acc > static_cast<uint64_t>(INT64_MAX) + 1u)
                    return false;
                if (acc == static_cast<uint64_t>(INT64_MAX) + 1u)
                    out = INT64_MIN;
                else
                    out = -static_cast<int64_t>(acc);
            }
            return true;
        }

        inline bool ParseDoubleFromString(std::string_view s, double& out)
        {
            // Locale-independent, strict: use std::from_chars (never
            // strtod, which is locale-dependent and accepts hex).
            if (s.empty())
                return false;
            const char* begin = s.data();
            const char* end   = s.data() + s.size();
            auto        res   = std::from_chars(begin, end, out);
            return res.ec == std::errc {} && res.ptr == end;
        }

        // Forward declaration: defined in JsonSerializer.hpp after the
        // primary JsonConverter template.
        template <typename T>
        bool ConvertJson(const JsonValue&          json,
                         T&                        out,
                         const JsonSerializerOptions& options,
                         std::string*              error);
    } // namespace json_detail

    // --- Primitive specializations -------------------------------------

    template <>
    struct JsonConverter<bool>
    {
        static bool TryRead(const JsonValue&          json,
                            bool&                     out,
                            const JsonSerializerOptions& /*options*/,
                            std::string*              error)
        {
            if (!json.IsBool())
            {
                if (error)
                    *error = "expected JSON boolean";
                return false;
            }
            out = std::get<bool>(json.data);
            return true;
        }

        static void Write(const bool&                 value,
                          JsonValue&                  json,
                          const JsonSerializerOptions& /*options*/)
        {
            json = JsonValue::FromBool(value);
        }
    };

    template <>
    struct JsonConverter<std::string>
    {
        static bool TryRead(const JsonValue&          json,
                            std::string&              out,
                            const JsonSerializerOptions& options,
                            std::string*              error)
        {
            if (json.IsString())
            {
                out = std::get<std::string>(json.data);
                return true;
            }
            if (options.numberHandling ==
                    JsonNumberHandling::AllowNumbersFromStrings &&
                json.IsNumber())
            {
                // Quoted-number fallback is handled by callers that see
                // a string; here we stringify numbers when explicitly
                // allowed (mirrors GetString fallback semantics).
                if (json.IsBool())
                    out = std::get<bool>(json.data) ? "true" : "false";
                else if (json.IsInt())
                    out = std::to_string(std::get<int64_t>(json.data));
                else if (json.IsUInt())
                    out = std::to_string(std::get<uint64_t>(json.data));
                else
                    out = std::to_string(std::get<double>(json.data));
                return true;
            }
            if (error)
                *error = "expected JSON string";
            return false;
        }

        static void Write(const std::string&          value,
                          JsonValue&                  json,
                          const JsonSerializerOptions& /*options*/)
        {
            json = JsonValue::FromString(value);
        }
    };

    template <>
    struct JsonConverter<double>
    {
        static bool TryRead(const JsonValue&          json,
                            double&                   out,
                            const JsonSerializerOptions& options,
                            std::string*              error)
        {
            if (json.IsDouble())
            {
                out = std::get<double>(json.data);
                return true;
            }
            if (json.IsInt())
            {
                out = static_cast<double>(std::get<int64_t>(json.data));
                return true;
            }
            if (json.IsUInt())
            {
                out = static_cast<double>(std::get<uint64_t>(json.data));
                return true;
            }
            if (options.numberHandling ==
                    JsonNumberHandling::AllowNumbersFromStrings &&
                json.IsString())
            {
                double v = 0.0;
                if (json_detail::ParseDoubleFromString(
                        std::get<std::string>(json.data), v))
                {
                    out = v;
                    return true;
                }
            }
            if (error)
                *error = "expected JSON number";
            return false;
        }

        static void Write(const double&               value,
                          JsonValue&                  json,
                          const JsonSerializerOptions& /*options*/)
        {
            json = JsonValue::FromDouble(value);
        }
    };

    // Integral types (excluding bool): strict number binding with
    // range checks, optional quoted-number fallback.
    template <typename T>
        requires(std::is_integral_v<std::remove_cvref_t<T>> &&
                 !std::is_same_v<std::remove_cvref_t<T>, bool>)
    struct JsonConverter<T>
    {
        using U = std::remove_cvref_t<T>;

        static bool TryRead(const JsonValue&          json,
                            T&                        out,
                            const JsonSerializerOptions& options,
                            std::string*              error)
        {
            auto fail = [&](const char* msg) {
                if (error)
                    *error = msg;
                return false;
            };
            if (json.IsInt())
            {
                const int64_t v = std::get<int64_t>(json.data);
                if constexpr (std::is_same_v<U, int64_t>)
                {
                    out = static_cast<T>(v);
                    return true;
                }
                else if constexpr (std::is_unsigned_v<U>)
                {
                    if (v < 0)
                        return fail("negative value for unsigned type");
                    if (static_cast<uint64_t>(v) >
                        static_cast<uint64_t>(
                            (std::numeric_limits<U>::max)()))
                        return fail("integer out of range");
                    out = static_cast<T>(v);
                    return true;
                }
                else
                {
                    if (v < static_cast<int64_t>(
                                (std::numeric_limits<U>::min)()) ||
                        v > static_cast<int64_t>(
                                (std::numeric_limits<U>::max)()))
                        return fail("integer out of range");
                    out = static_cast<T>(v);
                    return true;
                }
            }
            if (json.IsUInt())
            {
                const uint64_t v = std::get<uint64_t>(json.data);
                if (v > static_cast<uint64_t>(
                            (std::numeric_limits<U>::max)()))
                    return fail("integer out of range");
                if constexpr (std::is_signed_v<U>)
                {
                    if (v > static_cast<uint64_t>(
                                (std::numeric_limits<int64_t>::max)()) &&
                        sizeof(U) <= sizeof(int64_t))
                        return fail("integer out of range");
                }
                out = static_cast<T>(v);
                return true;
            }
            if (json.IsDouble())
            {
                out = static_cast<T>(std::get<double>(json.data));
                return true;
            }
            if (options.numberHandling ==
                    JsonNumberHandling::AllowNumbersFromStrings &&
                json.IsString())
            {
                const auto& s = std::get<std::string>(json.data);
                int64_t     i = 0;
                double      d = 0.0;
                if (json_detail::ParseNumberFromString(s, i))
                {
                    T tmp {};
                    JsonValue iv = JsonValue::FromInt(i);
                    // Recurse with Strict to reuse range checks.
                    JsonSerializerOptions strict = options;
                    strict.numberHandling = JsonNumberHandling::Strict;
                    return JsonConverter<T>::TryRead(iv, tmp, strict,
                                                     error) &&
                           (out = tmp, true);
                }
                if (json_detail::ParseDoubleFromString(s, d))
                {
                    out = static_cast<T>(d);
                    return true;
                }
            }
            return fail("expected JSON integer");
        }

        static void Write(const T&                    value,
                          JsonValue&                  json,
                          const JsonSerializerOptions& /*options*/)
        {
            if constexpr (std::is_unsigned_v<U> &&
                          sizeof(U) > sizeof(int64_t))
                json = JsonValue::FromUInt(static_cast<uint64_t>(value));
            else if constexpr (std::is_unsigned_v<U>)
                json = JsonValue::FromUInt(static_cast<uint64_t>(value));
            else
                json = JsonValue::FromInt(static_cast<int64_t>(value));
        }
    };

    template <typename T>
        requires(json_detail::is_vector_of_string_v<T>)
    struct JsonConverter<T>
    {
        static bool TryRead(const JsonValue&             json,
                            T&                           out,
                            const JsonSerializerOptions& /*options*/,
                            std::string*                 error)
        {
            if (!json.IsArray())
            {
                if (error)
                    *error = "expected JSON array";
                return false;
            }
            // Build into a temporary so a mid-array type mismatch does
            // not leave the destination partially filled.
            T tmp;
            for (auto& item : json.AsArray())
            {
                if (!item || !item->IsString())
                {
                    if (error)
                        *error = "expected string array element";
                    return false;
                }
                tmp.emplace_back(std::get<std::string>(item->data));
            }
            out = std::move(tmp);
            return true;
        }

        static void Write(const T&                     value,
                          JsonValue&                   json,
                          const JsonSerializerOptions& /*options*/)
        {
            json = JsonValue::FromArray();
            for (const auto& s : value)
                json.AsArray().push_back(
                    MakeArc<JsonValue>(JsonValue::FromString(s)));
        }
    };

    namespace json_detail
    {
        inline const JsonValue* FindMemberValue(
            const JsonValue::Object&   obj,
            std::string_view           memberName,
            const JsonSerializerOptions& options)
        {
            const std::string policyName =
                ApplyNamingPolicy(options.namingPolicy, memberName);

            if (!options.propertyNameCaseInsensitive)
            {
                auto it = obj.find(policyName);
                if (it != obj.end())
                    return it->second.get();
                // Back-compat: when a naming policy is set, also accept
                // the original C++ member name so existing payloads keep
                // binding.
                if (policyName != memberName)
                {
                    it = obj.find(std::string(memberName));
                    if (it != obj.end())
                        return it->second.get();
                }
                return nullptr;
            }

            for (const auto& [k, v] : obj)
            {
                if (JsonKeyEquals(k, policyName, true) ||
                    JsonKeyEquals(k, memberName, true))
                    return v.get();
            }
            return nullptr;
        }
    } // namespace json_detail

    /**
     * @brief Primary template: reflected structs.
     *
     * Binds each non-static data member by name, honoring
     * JsonSerializerOptions::namingPolicy and
     * ::propertyNameCaseInsensitive. Missing members keep their
     * defaults when allowMissingMembers is true; type mismatches
     * fail with a "member '<name>': ..." error.
     *
     * Specialize JsonConverter<T> (see above) to fully override this
     * for your type — equivalent to [JsonConverter] in .NET.
     */
    template <typename T>
    struct JsonConverter
    {
        static bool TryRead(const JsonValue&             json,
                            T&                           out,
                            const JsonSerializerOptions& options,
                            std::string*                 error)
        {
            if (!json.IsObject())
            {
                if (error)
                    *error = "expected JSON object";
                return false;
            }
            const auto& obj = json.AsObject();
            bool ok = true;
            std::string firstError;

            template for (constexpr auto member : std::define_static_array(
                               std::meta::nonstatic_data_members_of(
                                   ^^T,
                                   std::meta::access_context::current())))
            {
                constexpr auto name = std::meta::identifier_of(member);
                if constexpr (name.size() > 0)
                {
                    const JsonValue* child =
                        json_detail::FindMemberValue(obj, name, options);
                    if (child == nullptr)
                    {
                        if (!options.allowMissingMembers)
                        {
                            ok = false;
                            firstError =
                                "missing member '" + std::string(name) + "'";
                        }
                        continue;
                    }
                    using MemberT = std::remove_cvref_t<
                        decltype(out.[:member:])>;
                    MemberT tmp = out.[:member:];
                    std::string memberError;
                    bool        memberOk = false;
                    if (auto* rt = json_detail::FindRuntimeConverter(
                            options, std::type_index(typeid(MemberT))))
                    {
                        if (auto* typed = dynamic_cast<
                                const JsonConverterBase<MemberT>*>(rt))
                            memberOk = typed->TryReadTyped(*child, tmp,
                                                           options,
                                                           memberError);
                        else
                        {
                            memberError = "converter type mismatch";
                            memberOk    = false;
                        }
                    }
                    else
                    {
                        memberOk = JsonConverter<MemberT>::TryRead(
                            *child, tmp, options, &memberError);
                    }
                    if (!memberOk)
                    {
                        ok = false;
                        firstError = "member '" + std::string(name) +
                                     "': " + memberError;
                        // Keep going to report the first error but do
                        // not clobber already-bound members on failure.
                        continue;
                    }
                    out.[:member:] = std::move(tmp);
                }
            }

            if (!ok && error)
                *error = firstError;
            return ok;
        }

        static void Write(const T&                     value,
                          JsonValue&                   json,
                          const JsonSerializerOptions& options)
        {
            json = JsonValue::FromObject();
            // Reflection requires a mutable copy to access members via
            // [:member:] on a const object; copy is cheap for options
            // structs and keeps this API const-correct.
            T copy = value;
            template for (constexpr auto member : std::define_static_array(
                               std::meta::nonstatic_data_members_of(
                                   ^^T,
                                   std::meta::access_context::current())))
            {
                constexpr auto name = std::meta::identifier_of(member);
                if constexpr (name.size() > 0)
                {
                    using MemberT = std::remove_cvref_t<
                        decltype(copy.[:member:])>;
                    JsonValue child = JsonValue::Null();
                    if (auto* rt = json_detail::FindRuntimeConverter(
                            options, std::type_index(typeid(MemberT))))
                    {
                        if (auto* typed = dynamic_cast<
                                const JsonConverterBase<MemberT>*>(rt))
                            typed->WriteTyped(copy.[:member:], child,
                                              options);
                        else
                            JsonConverter<MemberT>::Write(copy.[:member:],
                                                          child, options);
                    }
                    else
                    {
                        JsonConverter<MemberT>::Write(copy.[:member:],
                                                      child, options);
                    }
                    const std::string key =
                        ApplyNamingPolicy(options.namingPolicy, name);
                    json.AsObject()[key] = MakeArc<JsonValue>(
                        std::move(child));
                }
            }
        }
    };

    namespace json_detail
    {
        template <typename T>
        void ConvertWrite(const T&                     value,
                          JsonValue&                   json,
                          const JsonSerializerOptions& options)
        {
            if (auto* rt = FindRuntimeConverter(
                    options, std::type_index(typeid(T))))
            {
                if (auto* typed =
                        dynamic_cast<const JsonConverterBase<T>*>(rt))
                {
                    typed->WriteTyped(value, json, options);
                    return;
                }
            }
            JsonConverter<T>::Write(value, json, options);
        }

        template <typename T>
        bool ConvertJson(const JsonValue&             json,
                         T&                           out,
                         const JsonSerializerOptions& options,
                         std::string*                 error)
        {
            if (auto* rt = FindRuntimeConverter(
                    options, std::type_index(typeid(T))))
            {
                if (auto* typed =
                        dynamic_cast<const JsonConverterBase<T>*>(rt))
                {
                    std::string err;
                    T           tmp {};
                    if (!typed->TryReadTyped(json, tmp, options, err))
                    {
                        if (error)
                            *error = err;
                        return false;
                    }
                    out = std::move(tmp);
                    return true;
                }
                if (error)
                    *error = "converter type mismatch";
                return false;
            }
            return JsonConverter<T>::TryRead(json, out, options, error);
        }
    } // namespace json_detail
} // namespace SKIRNIR_NAMESPACE
