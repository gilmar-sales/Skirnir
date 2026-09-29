#pragma once

#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "Skirnir/Configuration/Aliases.hpp"
#include "Skirnir/Json/JsonConverter.hpp"
#include "Skirnir/Json/JsonSerializer.hpp"
#include "Skirnir/Json/JsonSerializerOptions.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Reads typed values from a JSON object.
     *
     * Lookup honors JsonSerializerOptions::namingPolicy and
     * ::propertyNameCaseInsensitive (mirroring
     * System.Text.Json.JsonSerializerOptions). Conversion honors
     * custom JsonConverter<T> specializations and runtime converters
     * in options.converters, with JsonNumberHandling support.
     *
     * Missing or type-mismatched keys report failure and leave the
     * destination untouched.
     */
    class JsonObjectReader
    {
      public:
        explicit JsonObjectReader(simdjson::dom::object obj) : mObj(obj) {}

        explicit JsonObjectReader(simdjson::dom::object    obj,
                                  JsonSerializerOptions options) :
            mObj(obj), mOptions(std::move(options))
        {
        }

        /** @brief Returns true if @p key is present in the object. */
        bool Contains(std::string_view key) const
        {
            return Find(key) != nullptr;
        }

        bool Contains(std::string_view           key,
                      const JsonSerializerOptions& options) const
        {
            return FindWith(key, options) != nullptr;
        }

        /**
         * @brief Tries to read @p key into @p out. Returns true on success.
         */
        template <typename T>
        bool TryGet(std::string_view key, T& out) const
        {
            return TryGet(key, out, mOptions);
        }

        template <typename T>
        bool TryGet(std::string_view           key,
                    T&                         out,
                    const JsonSerializerOptions& options) const
        {
            const simdjson::dom::element* el = FindWith(key, options);
            if (el == nullptr)
                return false;
            return Convert(*el, out, options);
        }

      private:
        // Fast path: simdjson indexed lookup when no policy/case
        // folding is requested; otherwise scan with naming-policy and
        // case-insensitive comparison.
        const simdjson::dom::element* Find(std::string_view key) const
        {
            return FindWith(key, mOptions);
        }

        const simdjson::dom::element* FindWith(
            std::string_view           key,
            const JsonSerializerOptions& options) const
        {
            const bool usePolicy =
                options.namingPolicy != JsonNamingPolicy::None;
            // Fast O(1) path: exact match, no policy, case-sensitive.
            if (!usePolicy && !options.propertyNameCaseInsensitive)
            {
                simdjson::dom::element val;
                if (mObj.at_key(key).get(val) == simdjson::SUCCESS)
                {
                    mScratch = val;
                    return &mScratch;
                }
                return nullptr;
            }

            const std::string policyKey =
                ApplyNamingPolicy(options.namingPolicy, key);
            for (auto kv : mObj)
            {
                const std::string_view stored = kv.key;
                if (JsonKeyEquals(stored, policyKey,
                                  options.propertyNameCaseInsensitive) ||
                    (policyKey != key &&
                     JsonKeyEquals(stored, key,
                                   options.propertyNameCaseInsensitive)))
                {
                    mScratch = kv.value;
                    return &mScratch;
                }
            }
            return nullptr;
        }

        template <typename T>
        static bool Convert(simdjson::dom::element      el,
                            T&                          out,
                            const JsonSerializerOptions& options)
        {
            // Single conversion path via owned JsonValue so custom
            // converters, uint64 preservation, and vector-atomicity
            // fixes apply uniformly (instead of three divergent
            // hand-written Assign implementations).
            Arc<JsonValue> doc = ToJsonValue(el);
            if (!doc)
                return false;
            T           tmp = out;
            std::string err;
            if (!JsonSerializer::TryConvert(*doc, tmp, options, &err))
                return false;
            out = std::move(tmp);
            return true;
        }

        static Arc<JsonValue> ToJsonValue(simdjson::dom::element el)
        {
            switch (el.type())
            {
                case simdjson::dom::element_type::NULL_VALUE:
                    return MakeArc<JsonValue>(JsonValue::Null());
                case simdjson::dom::element_type::BOOL: {
                    bool v = false;
                    if (el.get_bool().get(v) != simdjson::SUCCESS)
                        return nullptr;
                    return MakeArc<JsonValue>(JsonValue::FromBool(v));
                }
                case simdjson::dom::element_type::INT64: {
                    int64_t v = 0;
                    if (el.get_int64().get(v) != simdjson::SUCCESS)
                        return nullptr;
                    return MakeArc<JsonValue>(JsonValue::FromInt(v));
                }
                case simdjson::dom::element_type::UINT64: {
                    uint64_t v = 0;
                    if (el.get_uint64().get(v) != simdjson::SUCCESS)
                        return nullptr;
                    return MakeArc<JsonValue>(JsonValue::FromUInt(v));
                }
                case simdjson::dom::element_type::DOUBLE: {
                    double v = 0.0;
                    if (el.get_double().get(v) != simdjson::SUCCESS)
                        return nullptr;
                    return MakeArc<JsonValue>(JsonValue::FromDouble(v));
                }
                case simdjson::dom::element_type::STRING: {
                    std::string_view sv;
                    if (el.get_string().get(sv) != simdjson::SUCCESS)
                        return nullptr;
                    return MakeArc<JsonValue>(
                        JsonValue::FromString(std::string(sv)));
                }
                case simdjson::dom::element_type::ARRAY: {
                    auto arr = MakeArc<JsonValue>(JsonValue::FromArray());
                    for (auto item : el.get_array())
                    {
                        auto child = ToJsonValue(item);
                        if (!child)
                            return nullptr;
                        arr->AsArray().push_back(std::move(child));
                    }
                    return arr;
                }
                case simdjson::dom::element_type::OBJECT: {
                    auto obj = MakeArc<JsonValue>(JsonValue::FromObject());
                    for (auto kv : el.get_object())
                        obj->AsObject()[std::string(kv.key)] =
                            ToJsonValue(kv.value);
                    return obj;
                }
            }
            return nullptr;
        }

        simdjson::dom::object mObj;
        JsonSerializerOptions mOptions;
        // simdjson returns elements by value; cache the matched element
        // so Find() can return a stable pointer without heap allocation.
        mutable simdjson::dom::element mScratch;
    };
} // namespace SKIRNIR_NAMESPACE
