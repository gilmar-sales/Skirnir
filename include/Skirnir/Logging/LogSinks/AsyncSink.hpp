#pragma once

#include "Skirnir/Export.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <stop_token>
#include <thread>

#include "Skirnir/Common/Arc.hpp"
#include "Skirnir/Logging/LogSinks/ILogSink.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Decorator that forwards records to an inner sink from a
     *        background thread, with a bounded queue.
     *
     * @c Write() never blocks the caller. When the queue is full, the
     *        new record is dropped and a counter is incremented
     *        (exposable via @c DroppedCount).
     */
    class SKR_API AsyncSink final : public ILogSink
    {
      public:
        explicit AsyncSink(Arc<ILogSink> inner,
                           std::size_t   queueCapacity = 8192);
        ~AsyncSink() override;

        void Write(const LogRecord& record) override;
        void Flush() override;

        std::uint64_t DroppedCount() const noexcept;

      private:
        void WorkerLoop(std::stop_token st);

        Arc<ILogSink>              mInner;
        std::mutex                 mMutex;
        std::condition_variable    mCv;
        std::deque<LogRecord>      mQueue;
        std::size_t                mCapacity;
        std::jthread               mWorker;
        bool                       mStopping   = false;
        std::uint64_t              mFlushSeq   = 0;
        std::uint64_t              mFlushedSeq = 0;
        std::atomic<std::uint64_t> mDropped { 0 };
    };
} // namespace SKIRNIR_NAMESPACE
