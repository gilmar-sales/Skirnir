#include "Skirnir/Logging/LogSinks/JsonSink.hpp"

#include "Detail.hpp"
#include "Skirnir/Json/JsonSerializer.hpp"
#include "Skirnir/Logging/LogRecord.hpp"

#include <mutex>
#include <utility>

namespace SKIRNIR_NAMESPACE
{
    namespace
    {
        Arc<JsonValue> LogRecordToJson(const LogRecord&            r,
                                       const JsonSerializerOptions& options)
        {
            auto doc = MakeArc<JsonValue>(JsonValue::FromObject());
            auto& obj = doc->AsObject();
            obj["level"] = MakeArc<JsonValue>(
                JsonValue::FromString(detail::LevelName(r.level)));
            obj["timestamp"] = MakeArc<JsonValue>(JsonValue::FromString(
                detail::FormatTimestamp(r.timestamp)));
            obj["category"] = MakeArc<JsonValue>(
                JsonValue::FromString(r.category));
            obj["message"] = MakeArc<JsonValue>(
                JsonValue::FromString(r.message));
            auto scopes = MakeArc<JsonValue>(JsonValue::FromArray());
            for (const auto& s : r.scopes)
                scopes->AsArray().push_back(MakeArc<JsonValue>(
                    JsonValue::FromString(s)));
            obj["scopes"] = std::move(scopes);
            (void)options;
            return doc;
        }
    } // namespace

    JsonSink::JsonSink(std::ostream& os) : mOs(&os)
    {
    }

    JsonSink::JsonSink(std::ostream& os, JsonSerializerOptions options) :
        mOs(&os), mJsonOptions(std::move(options))
    {
    }

    JsonSink::JsonSink(std::filesystem::path path) : mPath(std::move(path))
    {
        auto opened  = detail::OpenSecureLogFile(mPath);
        mFile        = opened.file;
        mCurrentSize = opened.currentSize;
    }

    JsonSink::JsonSink(std::filesystem::path path, FileSinkOptions options) :
        mPath(std::move(path)), mOptions([&] {
            FileSinkOptions o = options;
            if (o.maxBytes > 0 && o.maxFiles == 0)
                o.maxFiles = 1;
            return o;
        }())
    {
        if (mOptions.rotateOnOpen && mOptions.maxBytes > 0)
        {
            std::error_code ec;
            std::filesystem::remove(mPath, ec);
        }
        auto opened  = detail::OpenSecureLogFile(mPath);
        mFile        = opened.file;
        mCurrentSize = opened.currentSize;
    }

    JsonSink::JsonSink(std::filesystem::path path,
                       FileSinkOptions       fileOptions,
                       JsonSerializerOptions jsonOptions) :
        mPath(std::move(path)), mOptions([&] {
            FileSinkOptions o = fileOptions;
            if (o.maxBytes > 0 && o.maxFiles == 0)
                o.maxFiles = 1;
            return o;
        }()),
        mJsonOptions(std::move(jsonOptions))
    {
        if (mOptions.rotateOnOpen && mOptions.maxBytes > 0)
        {
            std::error_code ec;
            std::filesystem::remove(mPath, ec);
        }
        auto opened  = detail::OpenSecureLogFile(mPath);
        mFile        = opened.file;
        mCurrentSize = opened.currentSize;
    }

    JsonSink::JsonSink(std::filesystem::path   path,
                       JsonSerializerOptions options) :
        mPath(std::move(path)), mJsonOptions(std::move(options))
    {
        auto opened  = detail::OpenSecureLogFile(mPath);
        mFile        = opened.file;
        mCurrentSize = opened.currentSize;
    }

    JsonSink::~JsonSink()
    {
        if (mFile)
        {
            std::fclose(mFile);
            mFile = nullptr;
        }
    }

    void JsonSink::Write(const LogRecord& r)
    {
        // Owned-DOM serialization is infallible for LogRecord fields, so
        // unlike the previous simdjson::to_json path this never silently
        // drops a record. NDJSON requires a single line per record, so
        // force compact encoding even if options.request indented output.
        JsonSerializerOptions compact = mJsonOptions;
        compact.writeIndented         = false;
        std::string line =
            JsonSerializer::Serialize(LogRecordToJson(r, compact), compact);
        // simdjson::to_json did not include the trailing newline that
        // NDJSON expects; append it here.
        const std::size_t totalSize = line.size() + 1;

        std::lock_guard<std::mutex> lock(mMutex);

        if (mFile)
        {
            if (mOptions.maxBytes > 0 &&
                mCurrentSize + totalSize > mOptions.maxBytes)
            {
                std::fclose(mFile);
                mFile = nullptr;
                detail::RotateLogFile(mPath, mOptions.maxFiles);
                try
                {
                    auto reopened = detail::OpenSecureLogFile(mPath);
                    mFile         = reopened.file;
                    mCurrentSize  = reopened.currentSize;
                }
                catch (...)
                {
                }
            }

            if (mFile)
            {
                if (line.size() > 0)
                    std::fwrite(line.data(), 1, line.size(), mFile);
                std::fputc('\n', mFile);
                mCurrentSize += totalSize;
            }
        }
        else if (mOs)
        {
            (*mOs) << line << '\n';
        }
    }

    void JsonSink::Flush()
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mFile)
            std::fflush(mFile);
        else if (mOs)
            mOs->flush();
    }
} // namespace SKIRNIR_NAMESPACE
