#pragma once

#include "Skirnir/Export.hpp"

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Common/Reflection.hpp"
#include "Skirnir/Common/RwSpinLock.hpp"
#include "Skirnir/Logging/Format.hpp"
#include "Skirnir/Logging/LogLevel.hpp"
#include "Skirnir/Logging/LogRecord.hpp"
#include "Skirnir/Logging/LogSinks/AsyncSink.hpp"
#include "Skirnir/Logging/LogSinks/ILogSink.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace SKIRNIR_NAMESPACE
{
    class ConfigurationOptions;
    class LogScope;

    /**
     * @brief Configuration for the logging subsystem.
     *
     * Holds the default level, namespace-specific level overrides, and the
     * list of sinks that receive every @c LogRecord dispatched by any
     * @c Logger<T> in the application.
     *
     * @attention Sensitive data: Skirnir does not redact the contents
     * of log messages. Callers are responsible for never passing
     * credentials, authorization headers, session tokens, full request
     * bodies, or other PII as format arguments to @c Log*(). Once a
     * value reaches a @c FileSink or @c JsonSink it is written verbatim
     * to disk (subject only to control-character escaping), and any
     * filesystem permissions or rotation policy is the caller's to
     * configure.
     */
    class SKR_API LoggerOptions : public enable_arc_from_this<LoggerOptions>
    {
      public:
#ifdef NDEBUG
        LogLevel logLevel = LogLevel::Information;
#else
        LogLevel logLevel = LogLevel::Debug;
#endif

        /**
         * @brief When true (the default), the lazily-installed default
         *        sink chain is wrapped in an @c AsyncSink so the calling
         *        thread is never blocked by console/file I/O.
         *
         * Configurable via @c logging.async.enabled. Set to @c false to
         * restore the previous synchronous behavior (useful for tests
         * and tools that need guaranteed-delivery, in-order output).
         */
        bool asyncEnabled = true;

        /**
         * @brief Queue capacity used when @c asyncEnabled is true and
         *        no caller-provided @c AsyncSink is present.
         *
         * Records submitted while the queue is full are dropped and the
         * drop counter (see @c AsyncSink::DroppedCount) is incremented.
         * Configurable via @c logging.async.queueCapacity.
         */
        std::size_t asyncQueueCapacity = 8192;

        /**
         * @brief Configures the default log level from a configuration source.
         * @param config The configuration options
         * @param path The key path to the log level (default:
         * "logging.logLevel.default")
         */
        void ConfigureFrom(Arc<ConfigurationOptions> config,
                           std::string_view path = "logging.logLevel.default");

        std::uint64_t ConfigVersion() const noexcept
        {
            return mConfigVersion.load(std::memory_order_acquire);
        }

        template <typename T>
        LogLevel GetLogLevelFor()
        {
            constexpr auto typeName = refl::type_name<T>();
            constexpr auto typeNs   = refl::type_namespace<T>();

            std::shared_lock<std::shared_mutex> lock(mLogLevelsMutex);

            auto it = mLogLevels.find(std::string(typeName));
            if (it != mLogLevels.end())
            {
                return it->second;
            }

            it = mLogLevels.find(std::string(typeNs));
            if (it != mLogLevels.end())
            {
                return it->second;
            }

            // Check for partial matches (e.g., if namespaceValue is
            // "MyApp.Services" check for "MyApp")
            for (const auto& [key, level] : mLogLevels)
            {
                if (typeNs.size() > key.size() &&
                    typeNs.compare(0, key.size(), key) == 0 &&
                    typeNs[key.size()] == '.')
                {
                    return level;
                }
            }

            return logLevel;
        }

        // ----- Sink management ----------------------------------------

        /**
         * @brief Appends a sink. Returns *this for chaining.
         */
        LoggerOptions& AddSink(Arc<ILogSink> sink);

        const std::vector<Arc<ILogSink>>& Sinks() const noexcept
        {
            return mSinks;
        }

        /**
         * @brief Removes every configured sink. Useful when an
         *        extension wants to wrap the existing sinks in an
         *        @c AsyncSink.
         */
        void ClearSinks();

        /**
         * @brief Dispatches a record to every configured sink.
         *
         * Lazily appends a @c ConsoleSink the first time it is called with
         * an empty sink list, so existing applications that do not
         * configure logging keep producing output on the console.
         */
        void Dispatch(const LogRecord& record);

        // ----- Scope management ---------------------------------------

        /**
         * @brief Begins a log scope on the current thread. Returns a
         *        RAII handle that pops the scope on destruction.
         */
        Arc<LogScope> BeginScope(std::string name);

        /// @cond INTERNAL
        void                     PushScope(std::string name);
        void                     PopScope();
        std::vector<std::string> CurrentScopes() const;
        /// @endcond

      private:
        void PublishSinks();

        std::shared_ptr<const std::vector<Arc<ILogSink>>> SinkSnapshot() const;

        std::atomic<std::uint64_t>      mConfigVersion { 0 };
        std::map<std::string, LogLevel> mLogLevels;
        mutable std::shared_mutex       mLogLevelsMutex;
        mutable std::mutex              mSinksMutex;
        std::vector<Arc<ILogSink>>      mSinks;
        std::once_flag                  mDefaultSinkFlag;

        // Immutable snapshot of @c mSinks, so that @c Dispatch() never takes
        // @c mSinksMutex nor copies the vector. Replaced only with both
        // mutexes held; @c mSnapshotLock guards the pointer itself.
        std::shared_ptr<const std::vector<Arc<ILogSink>>> mSinkSnapshot;
        mutable RwSpinLock                                mSnapshotLock;
        std::atomic<bool> mSinkSnapshotDirty { true };
    };

    class ILogger
    {
    };

    template <typename T>
    class Logger : public ILogger
    {
      public:
        Logger(Arc<LoggerOptions> loggerOptions) :
            mLoggerOptions(std::move(loggerOptions))
        {
            const std::uint64_t v = mLoggerOptions->ConfigVersion();
            mLogLevel.store(mLoggerOptions->GetLogLevelFor<T>(),
                            std::memory_order_relaxed);
            mConfigVersion.store(v, std::memory_order_relaxed);
        }

        template <typename... TArgs>
        inline void LogTrace(detail::FormatString<TArgs...> fmt,
                             TArgs&&... args)
        {
            DispatchImpl(LogLevel::Trace, std::source_location::current(), fmt,
                         std::forward<TArgs>(args)...);
        }

        template <typename... TArgs>
        inline void LogDebug(detail::FormatString<TArgs...> fmt,
                             TArgs&&... args)
        {
            DispatchImpl(LogLevel::Debug, std::source_location::current(), fmt,
                         std::forward<TArgs>(args)...);
        }

        template <typename... TArgs>
        inline void LogInformation(detail::FormatString<TArgs...> fmt,
                                   TArgs&&... args)
        {
            DispatchImpl(LogLevel::Information, std::source_location::current(),
                         fmt, std::forward<TArgs>(args)...);
        }

        template <typename... TArgs>
        inline void LogWarning(detail::FormatString<TArgs...> fmt,
                               TArgs&&... args)
        {
            DispatchImpl(LogLevel::Warning, std::source_location::current(),
                         fmt, std::forward<TArgs>(args)...);
        }

        template <typename... TArgs>
        inline void LogError(detail::FormatString<TArgs...> fmt,
                             TArgs&&... args)
        {
            DispatchImpl(LogLevel::Error, std::source_location::current(), fmt,
                         std::forward<TArgs>(args)...);
        }

        template <typename... TArgs>
        inline void LogFatal(detail::FormatString<TArgs...> fmt,
                             TArgs&&... args)
        {
            DispatchImpl(LogLevel::Fatal, std::source_location::current(), fmt,
                         std::forward<TArgs>(args)...);
        }

        template <typename... TArgs>
        inline void Assert(bool assertion, detail::FormatString<TArgs...> fmt,
                           TArgs&&... args)
        {
#ifndef NDEBUG
            if (!assertion)
            {
                LogFatal(fmt, std::forward<TArgs>(args)...);
            }
#endif
        }

      private:
        LogLevel CurrentLogLevel() const
        {
            const std::uint64_t v = mLoggerOptions->ConfigVersion();
            if (v != mConfigVersion.load(std::memory_order_relaxed))
            {
                const LogLevel fresh = mLoggerOptions->GetLogLevelFor<T>();
                mLogLevel.store(fresh, std::memory_order_relaxed);
                mConfigVersion.store(v, std::memory_order_relaxed);
                return fresh;
            }
            return mLogLevel.load(std::memory_order_relaxed);
        }

        template <typename... TArgs>
        inline void DispatchImpl(LogLevel lvl, std::source_location loc,
                                 detail::FormatString<TArgs...> fmt,
                                 TArgs&&... args)
        {
            if (CurrentLogLevel() > lvl)
                return;

            std::string message =
                detail::Format(fmt, std::forward<TArgs>(args)...);

            LogRecord record;
            record.level     = lvl;
            record.timestamp = std::chrono::system_clock::now();
            record.category.assign(refl::type_name<T>());
            record.message = std::move(message);
            record.scopes  = mLoggerOptions->CurrentScopes();

            mLoggerOptions->Dispatch(record);

            if (lvl == LogLevel::Fatal)
            {
                throw std::runtime_error(record.message);
            }
        }

        mutable std::atomic<LogLevel>      mLogLevel;
        mutable std::atomic<std::uint64_t> mConfigVersion { 0 };
        Arc<LoggerOptions>                 mLoggerOptions;
    };

} // namespace SKIRNIR_NAMESPACE
