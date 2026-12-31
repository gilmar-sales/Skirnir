#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

#include <atomic>
#include <thread>

namespace logger_options_test
{
    struct Category
    {
    };

    class CountingSink final : public skr::ILogSink
    {
      public:
        void Write(const skr::LogRecord&) override { ++written; }

        std::atomic<int> written { 0 };
    };
} // namespace logger_options_test

using namespace logger_options_test;

TEST(LoggerOptionsSpec, SinksCanChangeWhileRecordsAreDispatched)
{
    constexpr int kIterations = 500;

    auto options = skr::MakeArc<skr::LoggerOptions>();
    options->AddSink(skr::MakeArc<CountingSink>());

    skr::Logger<Category> logger(options);
    std::atomic<bool>     stop { false };

    std::thread producer([&] {
        while (!stop.load())
            logger.LogError("record");
    });

    for (int iteration = 0; iteration < kIterations; ++iteration)
    {
        options->ClearSinks();
        options->AddSink(skr::MakeArc<CountingSink>());
    }

    stop = true;
    producer.join();
}

TEST(LoggerOptionsSpec, ExistingLoggersSeeALevelSetThroughATopLevelKey)
{
    auto options = skr::MakeArc<skr::LoggerOptions>();
    auto sink    = skr::MakeArc<CountingSink>();
    options->AddSink(sink);

    skr::Logger<Category> logger(options);

    options->ConfigureFrom(skr::ConfigurationBuilder()
                               .AddJsonString(R"({ "level": "Error" })")
                               .Build(),
                           "level");
    logger.LogWarning("below the configured level");

    EXPECT_EQ(sink->written.load(), 0);
}
