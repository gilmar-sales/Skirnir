#pragma once

#include <mutex>

#include "Skirnir/Logging/LogSinks/ILogSink.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Writes records to standard output.
     */
    class ConsoleSink final : public ILogSink
    {
      public:
        ConsoleSink() = default;

        void Write(const LogRecord& record) override;

      private:
        std::mutex mMutex;
    };
} // namespace SKIRNIR_NAMESPACE
