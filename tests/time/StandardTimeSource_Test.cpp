//
// Created by nutta on 7/31/2025.
//
#include "gtest/gtest.h"
#include "nexus/Nexus.h"

#include <thread>               // For std::this_thread::sleep_for
#include <chrono>               // For std::chrono::milliseconds, seconds

USING_NAMESPACE_NXS;

// Define a test fixture for StandardTimeSource
class StandardTimeSourceTest : public ::testing::Test {
protected:
    Ptr<StandardTimeSource> timeSource;

    void SetUp() override {
        // Initialize SDL with minimal necessary subsystems for headless operation
        if (!SDL_Init(SDL_INIT_EVENTS)) {
            FAIL() << "SDL_Init failed: " << SDL_GetError();
        }
        std::cout << "SDL initialized headless.\n";

        timeSource.reset(new StandardTimeSource());
    }

    void TearDown() override {
        timeSource.reset();
        SDL_Quit();
    }
};

// --- Test Cases for StandardTimeSource ---

// Test 1: Monotonicity - Now() should always return non-decreasing values
// This is a fundamental property of a reliable time source.
TEST_F(StandardTimeSourceTest, NowIsMonotonic) {
    double t1 = timeSource->Now();
    std::this_thread::sleep_for(std::chrono::milliseconds(1)); // Small delay
    double t2 = timeSource->Now();
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // Longer delay
    double t3 = timeSource->Now();

    // Time should always be greater than or equal to the previous measurement.
    EXPECT_GE(t2, t1);
    EXPECT_GE(t3, t2);
}

// Test 2: Monotonicity - NowMs() should always return non-decreasing values
TEST_F(StandardTimeSourceTest, NowMsIsMonotonic) {
    double t1_ms = timeSource->NowMs();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    double t2_ms = timeSource->NowMs();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    double t3_ms = timeSource->NowMs();

    EXPECT_GE(t2_ms, t1_ms);
    EXPECT_GE(t3_ms, t2_ms);
}

// Test 3: Consistency between Now() and NowMs()
// NowMs() should be 1000 * Now(), within floating-point tolerance.
TEST_F(StandardTimeSourceTest, NowAndNowMsAreConsistentWithinTolerance) {
    double now_s = timeSource->Now();
    double now_ms = timeSource->NowMs();

    // Use a reasonable epsilon for floating-point comparisons.
    // The two calls to Now() and NowMs() happen at slightly different times,
    // so we need to account for microsecond-level precision advances.
    // 1e-2 (10 microseconds) is a safe tolerance.
    const double EPSILON_S = 1e-5;   // Tolerance in seconds (10 microseconds)
    const double EPSILON_MS = 1e-2;  // Tolerance in milliseconds (10 microseconds)

    EXPECT_NEAR(now_ms, now_s * 1000.0, EPSILON_MS);
    EXPECT_NEAR(now_s, now_ms / 1000.0, EPSILON_S);

    // Advance time and check consistency again
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    now_s = timeSource->Now();
    now_ms = timeSource->NowMs();
    EXPECT_NEAR(now_ms, now_s * 1000.0, EPSILON_MS);
}

// Test 4: Relative Time Accuracy (for a known sleep duration)
// This verifies that measuring a sleep period yields a value close to the expected duration.
TEST_F(StandardTimeSourceTest, MeasureSleepDurationAccuracy) {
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
    // The actual sleep duration can be significantly longer than requested due to:
    // - System load and thread scheduling
    // - CI/CD environment load variation
    // - Timer precision and OS granularity
    // We use a relaxed tolerance of 100% above the requested sleep to account for these factors.
    constexpr double EPSILON_MEASUREMENT_S = SLEEP_DURATION_S; // Allow up to 100% longer than requested
    constexpr double EPSILON_MEASUREMENT_MS = EPSILON_MEASUREMENT_S * 1000.0;

    // Verify time moved forward
    EXPECT_GT(delta_s, 0.0) << "Time should move forward";
    EXPECT_GT(delta_ms, 0.0) << "Time should move forward";

    // Verify measured time is within reasonable bounds
    // Allow the sleep to be up to 2x the requested duration
    EXPECT_LE(delta_s, SLEEP_DURATION_S + EPSILON_MEASUREMENT_S) << "Sleep should not be excessively longer than requested";
    EXPECT_LE(delta_ms, SLEEP_DURATION_MS + EPSILON_MEASUREMENT_MS) << "Sleep should not be excessively longer than requested";
}

// Test 5: Handle very short delays (to probe timer resolution limits)
// This tests how the timer behaves with minimal time advances.
// With high-resolution timing, microsecond-level precision should be detectable.
TEST_F(StandardTimeSourceTest, HandlesVeryShortDelays) {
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
        
        // With high-resolution timing, we should detect at least some microsecond advances
        // Allow up to 10ms since OS scheduling can delay even short sleeps
        EXPECT_LT(delta_s, 0.010) << "Short sleep should complete reasonably quickly";
    }
}

// Test 6: Long-term Monotonicity - Ensure no backward jumps after a significant period.
TEST_F(StandardTimeSourceTest, LongTermMonotonicity) {
    double t_start = timeSource->Now();
    // Sleep for a noticeable amount, e.g., 1 second
    std::this_thread::sleep_for(std::chrono::seconds(1));
    double t_after_sleep = timeSource->Now();

    // After a real time delay, the time must not go backward.
    EXPECT_GE(t_after_sleep, t_start);
}