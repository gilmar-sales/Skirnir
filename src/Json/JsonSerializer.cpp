#include "Skirnir/Json/JsonSerializer.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <system_error>

#define SIMDJSON_STATIC_REFLECTION 1
#include <simdjson.h>

namespace SKIRNIR_NAMESPACE
{
    namespace
    {
        Arc<JsonValue> ConvertElement(simdjson::dom::element el)
        {
            switch (el.type())
            {
                case simdjson::dom::element_type::NULL_VALUE:
                    return MakeArc<JsonValue>(JsonValue::Null());
                case simdjson::dom::element_type::BOOL: {
                    bool v = false;
                    if (el.get_bool().get(v) != simdjson::SUCCESS)
                        return MakeArc<JsonValue>(JsonValue::Null());
                    return MakeArc<JsonValue>(JsonValue::FromBool(v));
                }
                case simdjson::dom::element_type::INT64: {
                    int64_t v = 0;
                    if (el.get_int64().get(v) != simdjson::SUCCESS)
                        return MakeArc<JsonValue>(JsonValue::Null());
                    return MakeArc<JsonValue>(JsonValue::FromInt(v));
                }
                case simdjson::dom::element_type::UINT64: {
                    uint64_t v = 0;
                    if (el.get_uint64().get(v) != simdjson::SUCCESS)
                        return MakeArc<JsonValue>(JsonValue::Null());
                    // Preserve full uint64 range (fixes truncation to
                    // int64 in the legacy merge path).
                    return MakeArc<JsonValue>(JsonValue::FromUInt(v));
                }
                case simdjson::dom::element_type::DOUBLE: {
                    double v = 0.0;
                    if (el.get_double().get(v) != simdjson::SUCCESS)
                        return MakeArc<JsonValue>(JsonValue::Null());
                    return MakeArc<JsonValue>(JsonValue::FromDouble(v));
                }
                case simdjson::dom::element_type::STRING: {
                    std::string_view sv;
                    if (el.get_string().get(sv) != simdjson::SUCCESS)
                        return MakeArc<JsonValue>(JsonValue::Null());
                    return MakeArc<JsonValue>(
                        JsonValue::FromString(std::string(sv)));
                }
                case simdjson::dom::element_type::ARRAY: {
                    auto arr = MakeArc<JsonValue>(JsonValue::FromArray());
                    for (auto item : el.get_array())
                        arr->AsArray().push_back(ConvertElement(item));
                    return arr;
                }
                case simdjson::dom::element_type::OBJECT: {
                    auto obj = MakeArc<JsonValue>(JsonValue::FromObject());
                    for (auto kv : el.get_object())
                        obj->AsObject()[std::string(kv.key)] =
                            ConvertElement(kv.value);
                    return obj;
                }
            }
            return MakeArc<JsonValue>(JsonValue::Null());
        }

        void WriteDouble(std::string& out, double v)
        {
            if (std::isnan(v) || std::isinf(v))
            {
                out += "null";
                return;
            }
            // Locale-independent shortest round-trip via std::to_chars.
            char buf[32] {};
            auto res = std::to_chars(buf, buf + sizeof(buf), v);
            if (res.ec == std::errc {})
                out.append(buf, res.ptr);
            else
            {
                std::snprintf(buf, sizeof(buf), "%.17g", v);
                out += buf;
            }
        }

        void WriteValue(const Arc<JsonValue>&        v,
                        const JsonSerializerOptions& options,
                        std::string& out, int depth)
        {
            if (!v)
            {
                out += "null";
                return;
            }
            const std::string indentUnit = "  ";
            auto writeIndent = [&](int d) {
                for (int i = 0; i < d; ++i)
                    out += indentUnit;
            };

            if (v->IsObject())
            {
                const auto& obj = v->AsObject();
                if (obj.empty())
                {
                    out += "{}";
                    return;
                }
                out.push_back('{');
                if (options.writeIndented)
                    out.push_back('\n');
                bool first = true;
                for (const auto& [k, child] : obj)
                {
                    if (!first)
                    {
                        out.push_back(',');
                        if (!options.writeIndented)
                        {
                            // compact
                        }
                        else
                            out.push_back('\n');
                    }
                    else if (options.writeIndented)
                    {
                        // first already after "{\n"
                    }
                    first = false;
                    if (options.writeIndented)
                        writeIndent(depth + 1);
                    JsonSerializer::AppendEscaped(out, k);
                    out.push_back(':');
                    if (options.writeIndented)
                        out.push_back(' ');
                    WriteValue(child, options, out, depth + 1);
                }
                if (options.writeIndented)
                {
                    out.push_back('\n');
                    writeIndent(depth);
                }
                out.push_back('}');
            }
            else if (v->IsArray())
            {
                const auto& arr = v->AsArray();
                if (arr.empty())
                {
                    out += "[]";
                    return;
                }
                out.push_back('[');
                if (options.writeIndented)
                    out.push_back('\n');
                bool first = true;
                for (const auto& child : arr)
                {
                    if (!first)
                    {
                        out.push_back(',');
                        if (options.writeIndented)
                            out.push_back('\n');
                    }
                    first = false;
                    if (options.writeIndented)
                        writeIndent(depth + 1);
                    WriteValue(child, options, out, depth + 1);
                }
                if (options.writeIndented)
                {
                    out.push_back('\n');
                    writeIndent(depth);
                }
                out.push_back(']');
            }
            else
            {
                std::visit(
                    [&](auto&& arg) {
                        using A = std::decay_t<decltype(arg)>;
                        if constexpr (std::is_same_v<A, std::monostate>)
                            out += "null";
                        else if constexpr (std::is_same_v<A, bool>)
                            out += arg ? "true" : "false";
                        else if constexpr (std::is_same_v<A, int64_t>)
                        {
                            char buf[24] {};
                            auto res = std::to_chars(
                                buf, buf + sizeof(buf), arg);
                            if (res.ec == std::errc {})
                                out.append(buf, res.ptr);
                            else
                                out += std::to_string(arg);
                        }
                        else if constexpr (std::is_same_v<A, uint64_t>)
                        {
                            char buf[24] {};
                            auto res = std::to_chars(
                                buf, buf + sizeof(buf), arg);
                            if (res.ec == std::errc {})
                                out.append(buf, res.ptr);
                            else
                                out += std::to_string(arg);
                        }
                        else if constexpr (std::is_same_v<A, double>)
                            WriteDouble(out, arg);
                        else if constexpr (std::is_same_v<A, std::string>)
                            JsonSerializer::AppendEscaped(out, arg);
                    },
                    v->data);
            }
        }

        std::string Sanitize(std::string_view s, std::size_t maxLen = 256)
        {
            std::string out;
            out.reserve((std::min)(s.size(), maxLen) + 8);
            std::size_t i = 0;
            for (; i < s.size() && out.size() < maxLen; ++i)
            {
                const unsigned char c = static_cast<unsigned char>(s[i]);
                if (c < 0x20 || c == 0x7f)
                {
                    if (out.size() + 6 > maxLen)
                        break;
                    char buf[8] {};
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out.append(buf);
                }
                else
                    out.push_back(static_cast<char>(c));
            }
            if (i < s.size())
                out.append("...");
            return out;
        }
    } // namespace

    Arc<JsonValue> SimdjsonBackend::Parse(std::string_view json,
                                         std::string_view what) const
    {
        simdjson::dom::parser parser;
        // simdjson requires padded input; copy into an owned string so
        // the returned JsonValue never aliases parser memory.
        std::string owned(json.data(), json.size());
        simdjson::dom::element el;
        auto error = parser.parse(owned).get(el);
        if (error != simdjson::SUCCESS)
            throw std::runtime_error(
                "Skirnir: failed to parse " + Sanitize(what) +
                " as JSON (" + simdjson::error_message(error) + ")");
        return ConvertElement(el);
    }

    namespace
    {
        std::mutex        gBackendMutex;
        Arc<IJsonBackend> gBackend;
    } // namespace

    Arc<IJsonBackend> JsonSerializer::DefaultBackend()
    {
        std::lock_guard<std::mutex> lock(gBackendMutex);
        if (!gBackend)
            gBackend = MakeArc<SimdjsonBackend>();
        return gBackend;
    }

    void JsonSerializer::SetDefaultBackend(Arc<IJsonBackend> backend)
    {
        std::lock_guard<std::mutex> lock(gBackendMutex);
        gBackend = std::move(backend);
    }

    Arc<JsonValue> JsonSerializer::Parse(std::string_view     json,
                                         std::string_view     what,
                                         const Arc<IJsonBackend>& backend)
    {
        Arc<IJsonBackend> active = backend ? backend : DefaultBackend();
        return active->Parse(json, what);
    }

    std::string JsonSerializer::Serialize(
        const Arc<JsonValue>&        value,
        const JsonSerializerOptions& options)
    {
        std::string out;
        WriteValue(value, options, out, 0);
        return out;
    }

    void JsonSerializer::AppendEscaped(std::string& out, std::string_view s)
    {
        out.push_back('"');
        for (char c : s)
        {
            switch (c)
            {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\b':
                    out += "\\b";
                    break;
                case '\f':
                    out += "\\f";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    if (static_cast<unsigned char>(c) < 0x20)
                    {
                        char buf[8] {};
                        std::snprintf(buf, sizeof(buf), "\\u%04x",
                                      static_cast<unsigned char>(c));
                        out += buf;
                    }
                    else
                    {
                        out.push_back(c);
                    }
                    break;
            }
        }
        out.push_back('"');
    }

    std::string JsonSerializer::EscapeToString(std::string_view s)
    {
        std::string out;
        AppendEscaped(out, s);
        return out;
    }
} // namespace SKIRNIR_NAMESPACE
