/**
 * @file tests/unit/test_video_repair.cpp
 * @brief Video repair protocol, packet retention and worker lifetime tests.
 */

// test includes
#include "../tests_common.h"

// standard includes
#include <chrono>
#include <cstdint>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

// lib includes
#include <boost/endian/conversion.hpp>

// local includes
#include "src/video_repair.h"

namespace {
  using namespace std::chrono_literals;
  using repair_t = stream::video_repair_t;  ///< Cache under test.

  /** @brief Encode a repair bitmap using the client wire layout. */
  std::string bitmap(std::uint16_t base, std::uint64_t bits) {
    std::string result(12, '\0');
    result[0] = 1;
    auto *data = reinterpret_cast<unsigned char *>(result.data());
    boost::endian::store_big_u16(data + 2, base);
    boost::endian::store_big_u64(data + 4, bits);
    return result;
  }

  TEST(VideoRepair, RequiresValidOptInAndSeparatesSessions) {
    repair_t cache, other;
    const auto now = repair_t::clock::now();
    cache.remember(1, {}, "before", now);
    EXPECT_FALSE(cache.request("", now));
    EXPECT_FALSE(cache.request(std::string(12, 0), now));
    EXPECT_FALSE(cache.request(std::string(12, 1), now));
    EXPECT_FALSE(cache.request(bitmap(1, 0), now));
    EXPECT_FALSE(cache.enabled());
    EXPECT_TRUE(cache.request(bitmap(0, 0), now));
    EXPECT_TRUE(cache.enabled());
    cache.remember(2, {}, {}, now);
    cache.remember(3, {}, std::string(2049, 'a'), now);
    cache.remember(4, {}, "ok", now);
    EXPECT_TRUE(cache.request(bitmap(1, 15), now));
    EXPECT_TRUE(other.request(bitmap(1, 15), now));
    EXPECT_EQ(cache.stats().requested, 4);
    EXPECT_EQ(cache.stats().queued, 1);
    EXPECT_EQ(other.stats().queued, 0);
  }

  TEST(VideoRepair, AcceptsAndroidEncoderBitmapAtWrap) {
    // Produced by the Android 12.2.14 repair sender for missing 65534 and 0.
    constexpr char hello[] = "\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00";
    constexpr char missing[] = "\x01\x00\xff\xfe\x00\x00\x00\x00\x00\x00\x00\x05";
    repair_t cache;
    const auto now = repair_t::clock::now();
    ASSERT_TRUE(cache.request({hello, 12}, now));
    cache.remember(65534, {}, "first", now);
    cache.remember(0, {}, "second", now);
    ASSERT_TRUE(cache.request({missing, 12}, now + 25ms));
    EXPECT_EQ(cache.stats().requested, 2);
    EXPECT_EQ(cache.stats().queued, 2);
  }

  TEST(VideoRepair, CopiesExactBytesAcrossSequenceWrapAndSuppressesDuplicateRequests) {
    repair_t cache;
    const auto now = repair_t::clock::now();
    cache.request(bitmap(0, 0), now);
    cache.remember(65535, "prefix", std::string("a\0b", 3), now);
    cache.remember(0, {}, "next", now);
    cache.remember(62, {}, "last", now);
    auto request = bitmap(65535, (std::uint64_t {1} << 63) | 3);
    cache.request(request, now + 1ms);
    cache.request(request, now + 2ms);
    cache.request(bitmap(0, 1), now + 6ms);
    cache.request(bitmap(0, 1), now + 12ms);
    ASSERT_EQ(cache.stats().queued, 4);
    std::stop_source stop;
    std::vector<std::string> sent;
    cache.run(stop.get_token(), [&](const std::string &bytes) {
      sent.push_back(bytes);
      if (sent.size() == 4) {
        stop.request_stop();
      }
      return bytes != "last";
    });
    EXPECT_EQ(sent, (std::vector<std::string> {std::string("prefixa\0b", 9), "next", "last", "next"}));
    EXPECT_EQ(cache.stats().sent, 3);
    EXPECT_EQ(cache.stats().failed, 1);
  }

  TEST(VideoRepair, DropsExpiredAndOverwrittenSlotsAndBoundsBurst) {
    repair_t cache;
    const auto now = repair_t::clock::now();
    cache.request(bitmap(0, 0), now);
    cache.remember(1, {}, "lost", now - 110ms);
    cache.request(bitmap(1, 1), now);
    EXPECT_EQ(cache.stats().queued, 0);
    cache.request(bitmap(1, 1), now - 105ms);
    cache.remember(2, {}, "old", now);
    cache.request(bitmap(2, 1), now);
    cache.remember(2 + repair_t::capacity, {}, "replacement", now);
    cache.request(bitmap(2, 1), now);
    cache.remember(3, {}, "fresh", now);
    cache.request(bitmap(3, 1), now);
    std::stop_source stop;
    cache.run(stop.get_token(), [&](const std::string &bytes) {
      EXPECT_EQ(bytes, "fresh");
      stop.request_stop();
      return true;
    });
    EXPECT_EQ(cache.stats().expired, 2);
    repair_t burst;
    burst.request(bitmap(0, 0), now);
    for (int i = 0; i < 256; ++i) {
      burst.remember(i, {}, "x", now);
    }
    for (int i = 0; i < 256; i += 64) {
      burst.request(bitmap(i, UINT64_MAX), now);
    }
    EXPECT_EQ(burst.stats().queued, 128);
    std::jthread worker([&](std::stop_token token) {
      cache.run(token, [](const auto &) {
        return false;
      });
    });
  }
}  // namespace
