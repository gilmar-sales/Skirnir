#include <gtest/gtest.h>

#include <Skirnir/Configuration.hpp>
#include <Skirnir/Json.hpp>

namespace json_spec
{
    struct ServerOptions
    {
        std::string host;
        int         port = 0;
        bool        ssl  = false;
    };

    struct CamelOptions
    {
        std::string hostName;
        int         maxRetries = 0;
    };

    // Custom value type to prove compile-time extensibility via
    // JsonConverter<T> specialization (like [JsonConverter] in .NET).
    struct Port
    {
        int value = 0;
    };

    struct WithPort
    {
        Port port;
    };
} // namespace json_spec

template <>
struct skr::JsonConverter<json_spec::Port>
{
    static bool TryRead(const skr::JsonValue&               json,
                        json_spec::Port&                    out,
                        const skr::JsonSerializerOptions&   options,
                        std::string*                        error)
    {
        if (json.IsInt())
        {
            out.value = static_cast<int>(std::get<int64_t>(json.data));
            return true;
        }
        if (json.IsUInt())
        {
            out.value = static_cast<int>(std::get<uint64_t>(json.data));
            return true;
        }
        if (options.numberHandling ==
                skr::JsonNumberHandling::AllowNumbersFromStrings &&
            json.IsString())
        {
            int64_t i = 0;
            if (skr::json_detail::ParseNumberFromString(
                    std::get<std::string>(json.data), i))
            {
                out.value = static_cast<int>(i);
                return true;
            }
        }
        if (error)
            *error = "expected port number";
        return false;
    }

    static void Write(const json_spec::Port&            value,
                      skr::JsonValue&                   json,
                      const skr::JsonSerializerOptions& /*options*/)
    {
        json = skr::JsonValue::FromInt(value.value);
    }
};

namespace json_spec
{
    // Runtime converter (options.converters) that uppercases strings.
    class UpperStringConverter final
        : public skr::JsonConverterBase<std::string>
    {
      public:
        bool TryReadTyped(const skr::JsonValue&             json,
                          std::string&                      out,
                          const skr::JsonSerializerOptions& /*options*/,
                          std::string& error) const override
        {
            if (!json.IsString())
            {
                error = "expected string";
                return false;
            }
            out = std::get<std::string>(json.data);
            for (auto& c : out)
                c = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(c)));
            return true;
        }

        void WriteTyped(const std::string&                value,
                        skr::JsonValue&                   json,
                        const skr::JsonSerializerOptions& /*options*/) const override
        {
            json = skr::JsonValue::FromString(value);
        }
    };

    class StubBackend final : public skr::IJsonBackend
    {
      public:
        skr::Arc<skr::JsonValue> Parse(
            std::string_view /*json*/,
            std::string_view /*what*/) const override
        {
            auto doc = skr::MakeArc<skr::JsonValue>(
                skr::JsonValue::FromObject());
            doc->AsObject()["stub"] = skr::MakeArc<skr::JsonValue>(
                skr::JsonValue::FromBool(true));
            return doc;
        }
    };
} // namespace json_spec

TEST(JsonSerializerSpec, NamingPolicyCamelCaseBinds)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"hostName": "h", "maxRetries": 3})")
                      .Build();
    skr::JsonSerializerOptions options;
    options.namingPolicy = skr::JsonNamingPolicy::CamelCase;
    auto opts = config->Bind<json_spec::CamelOptions>("", options);
    EXPECT_EQ(opts->hostName, "h");
    EXPECT_EQ(opts->maxRetries, 3);
}

TEST(JsonSerializerSpec, CaseInsensitiveBinds)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"HOST": "x", "PORT": 1})")
                      .Build();
    skr::JsonSerializerOptions options;
    options.propertyNameCaseInsensitive = true;
    auto opts = config->Bind<json_spec::ServerOptions>("", options);
    EXPECT_EQ(opts->host, "x");
    EXPECT_EQ(opts->port, 1);
}

TEST(JsonSerializerSpec, CaseSensitiveByDefaultRejects)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"HOST": "x"})")
                      .Build();
    auto opts = config->Bind<json_spec::ServerOptions>();
    EXPECT_EQ(opts->host, "");
}

TEST(JsonSerializerSpec, CustomSpecializationConverter)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"port": 8080})")
                      .Build();
    auto opts = config->Bind<json_spec::WithPort>();
    EXPECT_EQ(opts->port.value, 8080);
}

TEST(JsonSerializerSpec, NumberFromStringWhenAllowed)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"port": "9090"})")
                      .Build();
    skr::JsonSerializerOptions strict;
    EXPECT_EQ(config->Bind<json_spec::WithPort>("", strict)->port.value, 0);

    skr::JsonSerializerOptions lax;
    lax.numberHandling = skr::JsonNumberHandling::AllowNumbersFromStrings;
    EXPECT_EQ(config->Bind<json_spec::WithPort>("", lax)->port.value, 9090);
}

TEST(JsonSerializerSpec, RuntimeConverterOverrides)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"host": "abc", "port": 1})")
                      .Build();
    skr::JsonSerializerOptions options;
    options.AddConverter(
        skr::MakeArc<json_spec::UpperStringConverter>());
    auto opts = config->Bind<json_spec::ServerOptions>("", options);
    EXPECT_EQ(opts->host, "ABC");
}

TEST(JsonSerializerSpec, WriteIndentedVsCompact)
{
    auto doc = skr::MakeArc<skr::JsonValue>(skr::JsonValue::FromObject());
    doc->AsObject()["a"] = skr::MakeArc<skr::JsonValue>(
        skr::JsonValue::FromInt(1));

    skr::JsonSerializerOptions compact;
    EXPECT_EQ(skr::JsonSerializer::Serialize(doc, compact), R"({"a":1})");

    skr::JsonSerializerOptions indented;
    indented.writeIndented = true;
    const std::string pretty =
        skr::JsonSerializer::Serialize(doc, indented);
    EXPECT_NE(pretty.find('\n'), std::string::npos);
    EXPECT_NE(pretty.find("\"a\": 1"), std::string::npos);
}

TEST(JsonSerializerSpec, UInt64RoundTripsWithoutTruncation)
{
    auto config = skr::ConfigurationBuilder()
                      .AddJsonString(R"({"big": 18446744073709551615})")
                      .Build();
    // Previously truncated to int64 via static_cast; must survive the
    // merge serialize/parse round-trip as the full uint64 max.
    EXPECT_EQ(config->GetString("big"), "18446744073709551615");
}

TEST(JsonSerializerSpec, SerializeDeserializeRoundTrip)
{
    json_spec::ServerOptions src;
    src.host = "example";
    src.port = 1234;
    src.ssl  = true;

    const std::string json =
        skr::JsonSerializer::SerializeValue(src);
    EXPECT_NE(json.find("\"host\""), std::string::npos);

    const auto back = skr::JsonSerializer::Deserialize<json_spec::ServerOptions>(
        json);
    EXPECT_EQ(back.host, "example");
    EXPECT_EQ(back.port, 1234);
    EXPECT_TRUE(back.ssl);
}

TEST(JsonSerializerSpec, BackendIsReplaceable)
{
    auto stub = skr::MakeArc<json_spec::StubBackend>();
    auto doc  = skr::JsonSerializer::Parse(R"({"ignored": 1})", "test",
                                           stub);
    ASSERT_TRUE(doc->IsObject());
    EXPECT_TRUE(doc->AsObject().contains("stub"));
}
