#pragma once

#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <ostream>

#include "Skirnir/Json/JsonSerializerOptions.hpp"
#include "Skirnir/Logging/LogSinks/FileSink.hpp"
#include "Skirnir/Logging/LogSinks/ILogSink.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Emits records as NDJSON (one JSON object per line) to either
     *        an existing @c std::ostream or a file path.
     *
     *  When constructed with a path, the file is opened in **append**
     *  mode (not truncating) and is hardened against symlink/reparse-
     *  point substitution. Optional @c FileSinkOptions (rotation, etc.)
     *  apply to the file variant.
     *
     *  Serialization goes through Skirnir.Json.JsonSerializer with an
     *  owned JsonValue, so a custom backend (IJsonBackend) or custom
     *  LogRecord converter in JsonSerializerOptions::converters can
     *  override the output. Records are never silently dropped: the
     *  serializer is infallible for the owned DOM, unlike the previous
     *  simdjson::to_json path which returned nullopt on reflection
     *  gaps. NDJSON always uses compact (single-line) encoding;
     *  JsonSerializerOptions::writeIndented is ignored here to preserve
     *  the one-record-per-line invariant.
     */
    class JsonSink final : public ILogSink
    {
      public:
        explicit JsonSink(std::ostream& os);
        JsonSink(std::ostream& os, JsonSerializerOptions options);
        explicit JsonSink(std::filesystem::path path);
        JsonSink(std::filesystem::path path, FileSinkOptions options);
        JsonSink(std::filesystem::path    path,
                 FileSinkOptions          fileOptions,
                 JsonSerializerOptions    jsonOptions);
        JsonSink(std::filesystem::path path, JsonSerializerOptions options);

        void Write(const LogRecord& record) override;
        void Flush() override;

        const JsonSerializerOptions& JsonOptions() const noexcept
        {
            return mJsonOptions;
        }

        ~JsonSink() override;

      private:
        JsonSink(const JsonSink&)            = delete;
        JsonSink& operator=(const JsonSink&) = delete;

        std::FILE*            mFile = nullptr; // owned when non-null
        std::ostream*         mOs   = nullptr; // borrowed when non-null
        std::filesystem::path mPath;
        FileSinkOptions       mOptions;
        JsonSerializerOptions mJsonOptions;
        std::size_t           mCurrentSize = 0;
        std::mutex            mMutex;
    };
} // namespace SKIRNIR_NAMESPACE
