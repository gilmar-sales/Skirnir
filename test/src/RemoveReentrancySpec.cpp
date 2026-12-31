#include <Skirnir/Skirnir.hpp>

#include "gtest/gtest.h"

#include <chrono>
#include <exception>
#include <future>
#include <memory>
#include <thread>
#include <utility>

// Each call runs on its own thread with a timeout, so a deadlock fails the
// test instead of hanging the suite.

namespace
{
    using namespace std::chrono_literals;

    skr::ServiceProvider* gProvider      = nullptr;
    bool                  gOtherResolved = false;
    bool                  gScopeCreated  = false;

    class OtherService
    {
    };

    class ScopedOther
    {
    };

    class SingletonDependent
    {
      public:
        ~SingletonDependent()
        {
            if (gProvider)
            {
                gOtherResolved =
                    gProvider->GetService<OtherService>() != nullptr;
            }
        }
    };

    class ScopedDependent
    {
      public:
        ~ScopedDependent()
        {
            if (gProvider)
            {
                gOtherResolved =
                    gProvider->GetService<ScopedOther>() != nullptr;
            }
        }
    };

    class ScopedCreatingScope
    {
      public:
        ~ScopedCreatingScope()
        {
            if (gProvider)
            {
                gScopeCreated = gProvider->CreateServiceScope() != nullptr;
            }
        }
    };

    namespace keyed_reentrant
    {
        inline constexpr char key[] = "reentrant";

        class KeyedOther
        {
        };

        class KeyedDependent
        {
          public:
            ~KeyedDependent()
            {
                if (gProvider)
                {
                    gOtherResolved =
                        gProvider->GetKeyedService<KeyedOther>(key) != nullptr;
                }
            }
        };
    } // namespace keyed_reentrant

    class ReentrantSink final : public skr::ILogSink
    {
      public:
        explicit ReentrantSink(skr::LoggerOptions* options) : mOptions(options)
        {
        }

        ~ReentrantSink() override
        {
            if (mOptions)
            {
                mOptions->AddSink(skr::MakeArc<skr::NullSink>());
            }
        }

        void Write(const skr::LogRecord&) override {}

      private:
        skr::LoggerOptions* mOptions;
    };

    template <typename TFn>
    bool RunWithTimeout(TFn fn, std::chrono::seconds limit = 5s)
    {
        auto done   = std::make_shared<std::promise<void>>();
        auto future = done->get_future();

        std::thread([fn = std::move(fn), done]() mutable {
            try
            {
                fn();
                done->set_value();
            }
            catch (...)
            {
                done->set_exception(std::current_exception());
            }
        }).detach();

        if (future.wait_for(limit) != std::future_status::ready)
        {
            return false;
        }

        future.get();
        return true;
    }

    class ReentrancyGuard : public ::testing::Test
    {
      protected:
        void SetUp() override
        {
            gOtherResolved = false;
            gScopeCreated  = false;
        }

        void TearDown() override { gProvider = nullptr; }
    };
} // namespace

TEST_F(ReentrancyGuard, RemoveSingletonAllowsDestructorToResolveService)
{
    auto sp   = skr::ServiceCollection()
                    .AddSingleton<OtherService>()
                    .AddSingleton<SingletonDependent>()
                    .CreateServiceProvider();
    gProvider = sp.get();

    ASSERT_NE(sp->GetService<SingletonDependent>(), nullptr);

    bool removed = false;
    ASSERT_TRUE(RunWithTimeout([sp, &removed] {
        removed = sp->Remove<SingletonDependent>();
    })) << "Remove<SingletonDependent>() did not return (deadlock)";

    EXPECT_TRUE(removed);
    EXPECT_TRUE(gOtherResolved);
}

TEST_F(ReentrancyGuard, RemoveScopedAllowsDestructorToResolveService)
{
    auto sp = skr::ServiceCollection()
                  .AddScoped<ScopedOther>()
                  .AddScoped<ScopedDependent>()
                  .CreateServiceProvider();

    auto scope = sp->CreateServiceScope();
    gProvider  = scope->GetServiceProvider().get();
    ASSERT_NE(gProvider->GetService<ScopedDependent>(), nullptr);

    bool removed = false;
    ASSERT_TRUE(RunWithTimeout([sp, &removed] {
        removed = sp->Remove<ScopedDependent>();
    })) << "Remove<ScopedDependent>() did not return (deadlock)";

    EXPECT_TRUE(removed);
    EXPECT_TRUE(gOtherResolved);
}

TEST_F(ReentrancyGuard, RemoveScopedAllowsDestructorToCreateScope)
{
    auto sp   = skr::ServiceCollection()
                    .AddScoped<ScopedCreatingScope>()
                    .CreateServiceProvider();
    gProvider = sp.get();

    auto scope = sp->CreateServiceScope();
    ASSERT_NE(scope->GetServiceProvider()->GetService<ScopedCreatingScope>(),
              nullptr);

    ASSERT_TRUE(RunWithTimeout([sp] { sp->Remove<ScopedCreatingScope>(); }))
        << "Remove<ScopedCreatingScope>() did not return (deadlock)";

    EXPECT_TRUE(gScopeCreated);
}

TEST_F(ReentrancyGuard, RemoveKeyedSingletonAllowsDestructorToResolveService)
{
    using namespace keyed_reentrant;

    auto sp   = skr::ServiceCollection()
                    .AddKeyedSingleton<KeyedOther, KeyedOther>(key)
                    .AddKeyedSingleton<KeyedDependent, KeyedDependent>(key)
                    .CreateServiceProvider();
    gProvider = sp.get();

    ASSERT_NE(sp->GetKeyedService<KeyedDependent>(keyed_reentrant::key),
              nullptr);

    bool removed = false;
    ASSERT_TRUE(RunWithTimeout([sp, &removed] {
        removed = sp->Remove<KeyedDependent>();
    })) << "Remove<KeyedDependent>() did not return (deadlock)";

    EXPECT_TRUE(removed);
    EXPECT_TRUE(gOtherResolved);
}

TEST_F(ReentrancyGuard, ClearSinksAllowsSinkDestructorToAddSink)
{
    auto options = skr::MakeArc<skr::LoggerOptions>();
    options->AddSink(skr::MakeArc<ReentrantSink>(options.get()));

    ASSERT_TRUE(RunWithTimeout([options] { options->ClearSinks(); }))
        << "ClearSinks() did not return (deadlock)";
}
