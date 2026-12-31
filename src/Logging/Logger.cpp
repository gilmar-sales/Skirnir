#include "Skirnir/Logging/Logger.hpp"
#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Configuration.hpp"
#include "Skirnir/Logging/LogScope.hpp"
#include "Skirnir/Logging/LogSinks.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SKIRNIR_NAMESPACE
{
    namespace
    {
        std::vector<std::string>& ScopeStack()
        {
            thread_local std::vector<std::string> stack;
            return stack;
        }
    } // namespace

    static LogLevel ParseLogLevel(std::string_view level)
    {
        if (level == "Debug" || level == "debug" || level == "DEBUG")
            return LogLevel::Debug;
        if (level == "Trace" || level == "trace" || level == "TRACE")
            return LogLevel::Trace;
        if (level == "Information" || level == "Info" ||
            level == "information" || level == "INFO")
            return LogLevel::Information;
        if (level == "Warning" || level == "warn" || level == "WARNING")
            return LogLevel::Warning;
        if (level == "Error" || level == "error" || level == "ERROR")
            return LogLevel::Error;
        if (level == "Fatal" || level == "fatal" || level == "FATAL")
            return LogLevel::Fatal;
        if (level == "None" || level == "none" || level == "NONE")
            return LogLevel::None;

        throw std::invalid_argument(
            std::string("Skirnir: unknown log level '") + std::string(level) +
            "'. Valid values: Debug, Trace, Information, Warning, Error, "
            "Fatal, None");
    }

    void LoggerOptions::ConfigureFrom(Arc<ConfigurationOptions> config,
                                      std::string_view          path)
    {
        if (!config)
            return;

        // Everything is read and parsed before any option is touched, so an
        // invalid level leaves the current configuration as it was.
        std::optional<LogLevel> defaultLevel;
        if (auto level = config->GetString(path); !level.empty())
        {
            defaultLevel = ParseLogLevel(level);
        }

        // Async-sink options live under "logging.async.*" — the default
        // path is "logging.logLevel.default" so the parent is "logging".
        // We tolerate arbitrary paths by deriving the parent of @p path.
        std::string_view parent = path;
        if (const auto dot = parent.rfind('.'); dot != std::string_view::npos)
            parent = parent.substr(0, dot);

        const std::string enabledKey = std::string(parent) + ".async.enabled";
        const std::string capacityKey =
            std::string(parent) + ".async.queueCapacity";

        std::optional<std::size_t> capacity;
        if (config->HasKey(capacityKey))
        {
            if (const auto value = config->GetInt(capacityKey, 0); value > 0)
                capacity = static_cast<std::size_t>(value);
        }

        // Namespace-specific levels live in the same object that holds the
        // default key, so locate the parent section and iterate its members.
        std::vector<std::pair<std::string, LogLevel>> additions;
        if (const auto dot = path.rfind('.'); dot != std::string_view::npos)
        {
            const std::string_view defaultKey = path.substr(dot + 1);

            config->ForEachMember(
                path.substr(0, dot),
                [&](std::string_view key, simdjson::dom::element value) {
                    if (key == defaultKey || !value.is_string())
                        return;
                    std::string_view level;
                    if (value.get_string().get(level) != simdjson::SUCCESS)
                        return;
                    additions.emplace_back(
                        std::string(key), ParseLogLevel(level));
                });
        }

        {
            std::lock_guard<std::mutex> lock(mSinksMutex);
            // Read under the lock because an unreadable value keeps the
            // current one.
            if (config->HasKey(enabledKey))
                asyncEnabled = config->GetBool(enabledKey, asyncEnabled);
            asyncQueueCapacity = capacity.value_or(asyncQueueCapacity);
        }

        {
            std::unique_lock<std::shared_mutex> lock(mLogLevelsMutex);
            logLevel = defaultLevel.value_or(logLevel);
            for (auto& [key, level] : additions)
            {
                mLogLevels[std::move(key)] = level;
            }
        }

        mConfigVersion.fetch_add(1, std::memory_order_release);
    }

    void LoggerOptions::PublishSinks()
    {
        // Called with @c mSinksMutex held. The previous snapshot is released
        // after @c mSnapshotLock, so no sink is destroyed under it.
        std::shared_ptr<const std::vector<Arc<ILogSink>>> snapshot =
            std::make_shared<const std::vector<Arc<ILogSink>>>(mSinks);
        {
            std::unique_lock write(mSnapshotLock);
            mSinkSnapshot.swap(snapshot);
        }
        mSinkSnapshotDirty.store(false, std::memory_order_release);
    }

    std::shared_ptr<const std::vector<Arc<ILogSink>>> LoggerOptions::
        SinkSnapshot() const
    {
        std::shared_lock read(mSnapshotLock);
        return mSinkSnapshot;
    }

    void LoggerOptions::Dispatch(const LogRecord& record)
    {
        // Lazy default sink install. Only one thread wins the race; the
        // others see a non-empty mSinks on the snapshot read below.
        if (mSinkSnapshotDirty.load(std::memory_order_acquire))
        {
            std::call_once(mDefaultSinkFlag, [this] {
                std::lock_guard<std::mutex> lock(mSinksMutex);
                if (mSinks.empty())
                {
                    if (asyncEnabled)
                    {
                        mSinks.push_back(MakeArc<AsyncSink>(
                            MakeArc<ConsoleSink>(),
                            asyncQueueCapacity ? asyncQueueCapacity : 1));
                    }
                    else
                    {
                        mSinks.push_back(MakeArc<ConsoleSink>());
                    }
                }
                PublishSinks();
            });
            // Lost the call_once race OR had a non-empty sink list at
            // the moment of the check. Fall through to load the snapshot.
        }

        auto snap = SinkSnapshot();
        if (!snap)
        {
            std::lock_guard<std::mutex> lock(mSinksMutex);
            if (!mSinkSnapshot)
                PublishSinks();
            snap = mSinkSnapshot;
        }

        for (const auto& sink : *snap)
        {
            sink->Write(record);
        }
    }

    LoggerOptions& LoggerOptions::AddSink(Arc<ILogSink> sink)
    {
        if (sink)
        {
            std::lock_guard<std::mutex> lock(mSinksMutex);
            mSinks.push_back(std::move(sink));
            PublishSinks();
        }
        return *this;
    }

    void LoggerOptions::ClearSinks()
    {
        // A sink destructor may call AddSink, which takes mSinksMutex, so
        // sinks are released after the lock is gone.
        std::vector<Arc<ILogSink>>                        removed;
        std::shared_ptr<const std::vector<Arc<ILogSink>>> previousSnapshot;
        {
            std::lock_guard<std::mutex> lock(mSinksMutex);
            removed = std::move(mSinks);
            mSinks.clear();
            previousSnapshot = mSinkSnapshot;
            PublishSinks();
        }
    }

    void LoggerOptions::PushScope(std::string name)
    {
        ScopeStack().push_back(std::move(name));
    }

    void LoggerOptions::PopScope()
    {
        auto& stack = ScopeStack();
        if (!stack.empty())
            stack.pop_back();
    }

    std::vector<std::string> LoggerOptions::CurrentScopes() const
    {
        const auto& stack = ScopeStack();
        return { stack.begin(), stack.end() };
    }

    Arc<LogScope> LoggerOptions::BeginScope(std::string name)
    {
        return MakeArc<LogScope>(shared_from_this(), std::move(name));
    }
} // namespace SKIRNIR_NAMESPACE
