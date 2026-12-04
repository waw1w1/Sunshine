/**
 * @file tests/unit/test_video_pacing.cpp
 * @brief Regression tests for video batch scheduling.
 */

// test includes
#include "../tests_common.h"

// local includes
#include "src/thread_safe.h"
#include "src/video_pacing.h"

using namespace std::chrono_literals;

TEST(VideoPacing, RespondsToLossAndDecaysGradually) {
  stream::video_pacing_t pacing;
  const stream::video_pacing_t::clock::time_point start {};
  EXPECT_EQ(pacing.window(start, 120, 50000, 48000), 800us);
  pacing.report(false);
  EXPECT_EQ(pacing.window(start, 120, 50000, 48000), 2ms);
  pacing.report(true);
  EXPECT_EQ(pacing.window(start, 120, 50000, 48000), 6ms);
  EXPECT_EQ(pacing.strength(), 3u);
  EXPECT_EQ(pacing.window(start + 999ms, 240, 50000, 48000), 3ms);
  EXPECT_EQ(pacing.window(start + 1s, 120, 50000, 48000), 4ms);
  EXPECT_EQ(pacing.window(start + 2s, 120, 50000, 48000), 2ms);
  EXPECT_EQ(pacing.window(start + 3s, 120, 50000, 48000), 800us);
}

TEST(VideoPacing, LimitsSmallFramesAndSpreadsLargeFrames) {
  using pacing = stream::video_pacing_t;
  EXPECT_EQ(pacing::offset(4ms, 0, 40), 0us);
  EXPECT_EQ(pacing::offset(800us, 4, 8), 400us);
  EXPECT_EQ(pacing::offset(4ms, 100, 200), 2ms);
}

TEST(VideoPacing, DetectsQueuedAndStoppedVideo) {
  safe::queue_t<int> packets;
  EXPECT_FALSE(packets.peek());
  packets.raise(1);
  EXPECT_TRUE(packets.peek());
  packets.stop();
  EXPECT_FALSE(packets.peek());
}

TEST(VideoPacing, ScalesWithFrameRateBitrateAndFrameSize) {
  stream::video_pacing_t pacing;
  const stream::video_pacing_t::clock::time_point now {};
  EXPECT_EQ(pacing.window(now, 60, 100000, 48000), 1600us);
  EXPECT_EQ(pacing.window(now, 59.94, 100000, 0), 1602us);
  EXPECT_EQ(pacing.window(now, 144, 100000, 48000), 667us);
  EXPECT_EQ(pacing.window(now, 30, 5000, 48000), 80us);
  EXPECT_EQ(pacing.window(now, 30, 5000, 24000), 160us);
  pacing.report(true);
  pacing.report(true);
  EXPECT_EQ(pacing.window(now, 24, 500000, 48000), 12ms);
}
