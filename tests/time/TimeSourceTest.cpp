#include "gtest/gtest.h"
#include "nexus/Nexus.h"         // Interface

#include <thread>                // For std::this_thread::sleep_for
#include <chrono>                // For std::chrono::milliseconds, seconds
#include <iostream>              // For error output

USING_NAMESPACE_NXS;
using TimeSourceFactory = std::function<Ptr<ITimeSource>()>;

static Ptr<ITimeSource> CreateStandardTimeSource() {
    return Ptr<ITimeSource>(new StandardTimeSource());
}

static Ptr<ITimeSource> CreateHighResTimeSource() {
    return Ptr<ITimeSource>(new HighResTimeSource());
}

class TimeSourceTest : public ::testing::TestWithParam<TimeSourceFactory> {
protected:
    Ptr<ITimeSource> timeSource;  // ✅ Interface type, works with any implementation

    void SetUp() override {
        if (!SDL_Init(SDL_INIT_EVENTS)) FAIL() << "SDL_Init failed";
        TimeSourceFactory factory = GetParam();  // ✅ Factory pattern
        timeSource = factory();  // ✅ Dynamically create based on parameter
    }

    void TearDown() override {
        timeSource.reset();
        SDL_Quit();
    }
};
// --- Test Cases for HighResTimeSource ---

// Test 1: Monotonicity - Now() should always return non-decreasing values
// This is critical for game logic/physics.
TEST_P(TimeSourceTest, NowIsMonotonic) {
    double t1 = timeSource->Now();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    double t2 = timeSource->Now();
    EXPECT_GE(t2, t1);  // ✅ IDENTICAL logic, runs for all implementations
}

// Test 2: Monotonicity - NowMs() should always return non-decreasing values
TEST_P(TimeSourceTest, NowMsIsMonotonic) {
    double t1_ms = timeSource->NowMs();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    double t2_ms = timeSource->NowMs();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    double t3_ms = timeSource->NowMs();

    EXPECT_GE(t2_ms, t1_ms);
    EXPECT_GE(t3_ms, t2_ms);
}

// Test 3: Consistency between Now() and NowMs()
// Given that NowMs() is defined as Now() * 1000, this should be very precise.
TEST_P(TimeSourceTest, NowAndNowMsAreConsistent) {
    double now_s = timeSource->Now();
    double now_ms = timeSource->NowMs();

    // Use EXPECT_NEAR for floating-point comparisons.
    // The two calls to Now() and NowMs() happen at slightly different times,
    // so we need to account for microsecond-level precision advances.
    // 0.01 ms (10 microseconds) is a safe tolerance.
    const double EPSILON_MS = 1e-2;  // 0.01 ms tolerance (10 microseconds)
    const double EPSILON_S = EPSILON_MS / 1000.0;  // 1e-5 s tolerance

    EXPECT_NEAR(now_ms, now_s * 1000.0, EPSILON_MS);
    // Check the reverse conversion with consistent epsilon
    EXPECT_NEAR(now_s, now_ms / 1000.0, EPSILON_S);
}

// Test 4: Relative Time Accuracy (for a known sleep duration)
// This verifies that measuring a sleep period yields a value close to the expected duration.
TEST_P(TimeSourceTest, MeasureSleepDurationAccuracy) {
    constexpr double SLEEP_DURATION_MS = 50.0; // Expected sleep in milliseconds
    constexpr double SLEEP_DURATION_S = SLEEP_DURATION_MS / 1000.0; // Expected sleep in seconds

    double start_s = timeSource->Now();
    double start_ms = timeSource->NowMs();

    std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(SLEEP_DURATION_MS)));

    double end_s = timeSource->Now();
    double end_ms = timeSource->NowMs();

    double delta_s = end_s - start_s;
    double delta_ms = end_ms - start_ms;

    // IMPORTANT: Operating system scheduling is not perfectly precise.
    // Even with high-resolution timing, the actual sleep duration can vary due to:
    // - System load and thread scheduling
    // - CI/CD environment load variation
    // - Timer granularity and OS capabilities
    // We allow ±50ms tolerance to account for these realistic variations.
    constexpr double EPSILON_MEASUREMENT_S = 0.05; // allow up to 50 milliseconds deviation
    constexpr double EPSILON_MEASUREMENT_MS = EPSILON_MEASUREMENT_S * 1000.0;

    EXPECT_NEAR(delta_s, SLEEP_DURATION_S, EPSILON_MEASUREMENT_S);
    EXPECT_NEAR(delta_ms, SLEEP_DURATION_MS, EPSILON_MEASUREMENT_MS);
}

// Test 5: Handle very short delays (to probe timer resolution limits)
// This tests how the timer behaves with minimal time advances.
// With high-resolution timing, microsecond-level precision should be detectable.
TEST_P(TimeSourceTest, HandlesVeryShortDelays) {
    // Test multiple micro-sleep durations to verify timer resolution
    std::array<std::chrono::microseconds, 3> sleepDurations = {
        std::chrono::microseconds(10),
        std::chrono::microseconds(100),
        std::chrono::microseconds(500)
    };

    for (auto sleepDuration : sleepDurations) {
        double start_s = timeSource->Now();
        std::this_thread::sleep_for(sleepDuration);
        double end_s = timeSource->Now();
        double delta_s = end_s - start_s;

        // The delta should be non-negative (time always moves forward)
        EXPECT_GE(delta_s, 0.0) << "Time should not go backward";
        
        // With high-resolution timing, we should detect microsecond advances
        // Allow up to 10ms since OS scheduling can delay even short sleeps
        EXPECT_LT(delta_s, 0.010) << "Short sleep should complete reasonably quickly";
    }
}

// Test 6: Long-term Monotonicity - Ensure no backward jumps after a significant period.
TEST_P(TimeSourceTest, LongTermMonotonicity) {
    double t_start = timeSource->Now();
    // Sleep for a noticeable amount, e.g., 1 second
    std::this_thread::sleep_for(std::chrono::seconds(1));
    double t_after_sleep = timeSource->Now();

    // After a real time delay, the time must not go backward.
    EXPECT_GE(t_after_sleep, t_start);
}

INSTANTIATE_TEST_SUITE_P(
    StandardTimeSource,                           // Test suite name prefix
    TimeSourceTest,                               // Parameterized fixture class
    ::testing::Values(CreateStandardTimeSource),  // Parameter values (single factory)
    [](const ::testing::TestParamInfo<TimeSourceFactory>& info) {
        return "StandardTimeSource";              // Custom test name suffix
    }
);

INSTANTIATE_TEST_SUITE_P(
    HighResTimeSource,                           // Test suite name prefix
    TimeSourceTest,                               // Parameterized fixture class
    ::testing::Values(CreateHighResTimeSource),  // Parameter values (single factory)
    [](const ::testing::TestParamInfo<TimeSourceFactory>& info) {
        return "HighResTimeSource";              // Custom test name suffix
    }
);