#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Skirnir/Common/Arc.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Backend-independent JSON value (owned DOM).
     *
     * Unlike simdjson::dom::element, a JsonValue owns its storage and
     * has no parser-lifetime requirements. It is the currency type of
     * the JsonSerializer abstraction: backends parse into it, converters
     * read/write it, and Configuration/Logging build on top of it.
     */
    struct JsonValue
    {
        using Object = std::map<std::string, Arc<JsonValue>>;
        using Array  = std::vector<Arc<JsonValue>>;

        std::variant<std::monostate, bool, int64_t, uint64_t, double,
                     std::string, Arc<Object>, Arc<Array>>
            data;

        static JsonValue Null()
        {
            return JsonValue { std::monostate {} };
        }

        static JsonValue FromBool(bool b)
        {
            return JsonValue { b };
        }

        static JsonValue FromInt(int64_t i)
        {
            return JsonValue { i };
        }

        static JsonValue FromUInt(uint64_t u)
        {
            return JsonValue { u };
        }

        static JsonValue FromDouble(double d)
        {
            return JsonValue { d };
        }

        static JsonValue FromString(std::string s)
        {
            return JsonValue { std::move(s) };
        }

        static JsonValue FromObject()
        {
            return JsonValue { MakeArc<Object>() };
        }

        static JsonValue FromArray()
        {
            return JsonValue { MakeArc<Array>() };
        }

        bool IsNull() const
        {
            return std::holds_alternative<std::monostate>(data);
        }

        bool IsBool() const
        {
            return std::holds_alternative<bool>(data);
        }

        bool IsInt() const
        {
            return std::holds_alternative<int64_t>(data);
        }

        bool IsUInt() const
        {
            return std::holds_alternative<uint64_t>(data);
        }

        bool IsDouble() const
        {
            return std::holds_alternative<double>(data);
        }

        bool IsNumber() const
        {
            return IsInt() || IsUInt() || IsDouble();
        }

        bool IsString() const
        {
            return std::holds_alternative<std::string>(data);
        }

        bool IsObject() const
        {
            return std::holds_alternative<Arc<Object>>(data);
        }

        bool IsArray() const
        {
            return std::holds_alternative<Arc<Array>>(data);
        }

        Object& AsObject()
        {
            return *std::get<Arc<Object>>(data);
        }

        const Object& AsObject() const
        {
            return *std::get<Arc<Object>>(data);
        }

        Array& AsArray()
        {
            return *std::get<Arc<Array>>(data);
        }

        const Array& AsArray() const
        {
            return *std::get<Arc<Array>>(data);
        }
    };

    inline Arc<JsonValue> MakeJsonNull()
    {
        return MakeArc<JsonValue>(JsonValue::Null());
    }
} // namespace SKIRNIR_NAMESPACE
