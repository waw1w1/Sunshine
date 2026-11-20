/**
 * @file tests/unit/platform/windows/test_capture_timestamps.cpp
 * @brief Tests for the Windows desktop capture timestamp conversions.
 */

// test includes
#include "../../../tests_common.h"

#ifdef _WIN32
  // standard includes
  #include <array>
  #include <chrono>
  #include <cstddef>
  #include <cstdint>
  #include <initializer_list>
  #include <limits>
  #include <ratio>
  #include <utility>

  // local includes
  #include "src/platform/windows/misc.h"

using namespace std::chrono_literals;

/**
 * @brief Verify raw QPC conversion and signed truncation at different frequencies.
 */
TEST(WindowsCaptureTimestampTest, ConvertsSignedQpcDifferencesAtDifferentFrequencies) {
  const auto reference_time = std::chrono::steady_clock::time_point {} + 42s;

  EXPECT_EQ(platf::ddx_frame_timestamp(25'001, reference_time, 1, 10'000'000), reference_time + 2500us);
  EXPECT_EQ(platf::ddx_frame_timestamp(25'001, reference_time, 1, 2'500'000), reference_time + 10ms);
  EXPECT_EQ(platf::ddx_frame_timestamp(18, reference_time, 17, 3'000'000), reference_time + 333ns);
  EXPECT_EQ(platf::ddx_frame_timestamp(17, reference_time, 18, 3'000'000), reference_time - 333ns);
  EXPECT_EQ(platf::ddx_frame_timestamp(17, reference_time, 17, 3'000'000), reference_time);
}

/**
 * @brief Verify the DDX conversion uses the system's actual performance counter frequency.
 */
TEST(WindowsCaptureTimestampTest, ConvertsOneSecondAtTheSystemQpcFrequency) {
  LARGE_INTEGER frequency;
  ASSERT_TRUE(QueryPerformanceFrequency(&frequency));
  const auto qpc_before = platf::qpc_counter();
  const auto steady_before = std::chrono::steady_clock::now();
  const auto frame_counter = qpc_before + frequency.QuadPart;
  const auto timestamp = platf::ddx_frame_timestamp(frame_counter);
  const auto steady_after = std::chrono::steady_clock::now();
  const auto qpc_after = platf::qpc_counter();

  EXPECT_GE(timestamp, platf::ddx_frame_timestamp(frame_counter, steady_before, qpc_after, frequency.QuadPart));
  EXPECT_LE(timestamp, steady_after + 1s);
}

/**
 * @brief Verify large QPC readings retain precision and only the final timestamp can saturate.
 */
TEST(WindowsCaptureTimestampTest, PreservesPrecisionAndClampsDdxTimestamps) {
  using time_point = std::chrono::steady_clock::time_point;
  constexpr auto min_counter = std::numeric_limits<int64_t>::min();
  constexpr auto max_counter = std::numeric_limits<int64_t>::max();
  constexpr auto exact_difference = 9'007'199'254'740'993LL;

  EXPECT_EQ(platf::ddx_frame_timestamp(max_counter, time_point {}, max_counter - 7, 3'000'000), time_point {} + 2333ns);
  EXPECT_EQ(platf::ddx_frame_timestamp(max_counter, time_point {}, max_counter - exact_difference, 1'000'000'000), time_point {} + std::chrono::nanoseconds {exact_difference});
  EXPECT_EQ(platf::ddx_frame_timestamp(min_counter, time_point {}, max_counter, 2'000'000'000), time_point::min() + 1ns);
  EXPECT_EQ(platf::ddx_frame_timestamp(max_counter, time_point {}, min_counter, 1'000'000'000), time_point::max());
  EXPECT_EQ(platf::ddx_frame_timestamp(min_counter, time_point {}, max_counter, 1'000'000'000), time_point::min());

  EXPECT_EQ(platf::ddx_frame_timestamp(max_counter, time_point {} - 42s, -1, 1'000'000'000), time_point::max() - 42s + 1ns);
  EXPECT_EQ(platf::ddx_frame_timestamp(min_counter, time_point {} + 42s, 1, 1'000'000'000), time_point::min() + 42s - 1ns);
}

/**
 * @brief Verify WGC's 100 ns timestamps share the QPC origin and support either offset sign.
 */
TEST(WindowsCaptureTimestampTest, MapsWgcTimeBeforeAndAfterTheReferenceSample) {
  const auto reference_time = std::chrono::steady_clock::time_point {} + 42s;
  constexpr auto reference_counter = 12'000'001;
  constexpr auto frequency = 3'000'000;

  EXPECT_EQ(platf::wgc_frame_timestamp(platf::wgc_system_relative_time_t {40'000'000}, reference_time, reference_counter, frequency), reference_time - 333ns);
  EXPECT_EQ(platf::wgc_frame_timestamp(platf::wgc_system_relative_time_t {40'000'006}, reference_time, reference_counter, frequency), reference_time + 267ns);
}

/**
 * @brief Verify the production WGC converter samples both clocks to map a fixed timestamp.
 */
TEST(WindowsCaptureTimestampTest, MapsWgcTimeUsingTheSystemClocks) {
  LARGE_INTEGER frequency;
  ASSERT_TRUE(QueryPerformanceFrequency(&frequency));
  constexpr platf::wgc_system_relative_time_t frame_time = 53s;
  const auto qpc_before = platf::qpc_counter();
  const auto steady_before = std::chrono::steady_clock::now();
  const auto timestamp = platf::wgc_frame_timestamp(frame_time);
  const auto steady_after = std::chrono::steady_clock::now();
  const auto qpc_after = platf::qpc_counter();

  // Bound each reference reading independently so a pause between reads only widens the interval.
  EXPECT_GE(timestamp, platf::ddx_frame_timestamp(0, steady_before, qpc_after, frequency.QuadPart) + frame_time);
  EXPECT_LE(timestamp, platf::ddx_frame_timestamp(0, steady_after, qpc_before, frequency.QuadPart) + frame_time);
}

/**
 * @brief Verify large system-relative readings are kept wide until their offsets cancel.
 */
TEST(WindowsCaptureTimestampTest, MapsWgcTimesBeyondTheNanosecondRange) {
  const auto reference_time = std::chrono::steady_clock::time_point {} + 42s;
  constexpr auto reference_counter = 30'000'000'000'000'000LL;
  constexpr auto reference_wgc_count = 100'000'000'000'000'000LL;
  constexpr auto frequency = 3'000'000;

  EXPECT_EQ(platf::wgc_frame_timestamp(platf::wgc_system_relative_time_t {reference_wgc_count - 1}, reference_time, reference_counter, frequency), reference_time - 100ns);
  EXPECT_EQ(platf::wgc_frame_timestamp(platf::wgc_system_relative_time_t {-reference_wgc_count + 1}, reference_time, -reference_counter, frequency), reference_time + 100ns);
  EXPECT_EQ(platf::wgc_frame_timestamp(platf::wgc_system_relative_time_t::max(), reference_time, 0, frequency), std::chrono::steady_clock::time_point::max());
  EXPECT_EQ(platf::wgc_frame_timestamp(platf::wgc_system_relative_time_t::min(), reference_time, 0, frequency), std::chrono::steady_clock::time_point::min());
}

/**
 * @brief Verify the mapped intervals preserve frame cadence and genuine frame jitter despite irregular callbacks.
 */
TEST(WindowsCaptureTimestampTest, KeepsFrameCadenceWhenCaptureCallbacksJitter) {
  using time_point = std::chrono::steady_clock::time_point;
  constexpr std::array frame_rates {std::pair {60'000, 1001}, std::pair {60, 1}, std::pair {120, 1}};
  constexpr std::array callback_delays {500us, 4000us, 1250us, 3500us, 2000us, 750us};
  constexpr int64_t frequency = 3'579'545;
  constexpr std::chrono::nanoseconds qpc_tick {(std::nano::den + frequency - 1) / frequency};
  constexpr std::chrono::nanoseconds wgc_tick = platf::wgc_system_relative_time_t {1};
  constexpr auto qpc_origin = 37s;
  constexpr auto steady_origin = time_point {} + 42s;

  const auto to_qpc = [](std::chrono::nanoseconds elapsed) {
    return elapsed.count() * frequency / std::nano::den;
  };

  for (const auto &[numerator, denominator] : frame_rates) {
    std::chrono::nanoseconds previous_frame_time {}, previous_callback_time {};
    time_point previous_ddx {}, previous_wgc {};
    for (std::size_t frame = 0; frame < callback_delays.size(); ++frame) {
      SCOPED_TRACE(::testing::Message() << numerator << '/' << denominator << " Hz, frame " << frame);
      // One frame arrives late at the source. The two intervals it affects should retain that shift.
      const auto frame_jitter = frame == 3 ? 650us : 0us;
      const auto frame_time = std::chrono::nanoseconds {static_cast<int64_t>(frame) * std::nano::den * denominator / numerator} + frame_jitter;
      const auto callback_time = frame_time + callback_delays[frame];
      const auto reference_time = steady_origin + callback_time;
      const auto reference_counter = to_qpc(qpc_origin + callback_time);
      const auto ddx = platf::ddx_frame_timestamp(to_qpc(qpc_origin + frame_time), reference_time, reference_counter, frequency);
      const auto wgc_time = std::chrono::duration_cast<platf::wgc_system_relative_time_t>(qpc_origin + frame_time);
      const auto wgc = platf::wgc_frame_timestamp(wgc_time, reference_time, reference_counter, frequency);

      if (frame > 0) {
        const auto expected_interval = frame_time - previous_frame_time;
        EXPECT_GE(std::chrono::abs(callback_time - previous_callback_time - expected_interval), 1ms);
        EXPECT_LE(std::chrono::abs(ddx - previous_ddx - expected_interval), 2 * qpc_tick);
        EXPECT_LE(std::chrono::abs(wgc - previous_wgc - expected_interval), qpc_tick + wgc_tick);
      }
      previous_frame_time = frame_time;
      previous_callback_time = callback_time;
      previous_ddx = ddx;
      previous_wgc = wgc;
    }
  }
}

/**
 * @brief Verify absent or invalid frequencies do not produce spurious timestamps.
 */
TEST(WindowsCaptureTimestampTest, HandlesInvalidQpcFrequencies) {
  const auto reference_time = std::chrono::steady_clock::time_point {} + 42s;
  constexpr auto frame_time = platf::wgc_system_relative_time_t {10'000'000};

  for (const auto frequency : {0, -1}) {
    EXPECT_EQ(platf::ddx_frame_timestamp(200, reference_time, 100, frequency), reference_time);
    EXPECT_EQ(platf::wgc_frame_timestamp(frame_time, reference_time, 200, frequency), reference_time);
  }
}
#endif
