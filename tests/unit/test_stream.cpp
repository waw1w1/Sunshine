/**
 * @file tests/unit/test_stream.cpp
 * @brief Test src/stream.*
 */

// test includes
#include "../tests_common.h"

// standard includes
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// lib includes
#include <rs.h>

// local includes
#include <src/network.h>
#include <src/stream_client_feedback.h>

namespace stream {
  std::vector<uint8_t> concat_and_insert(uint64_t insert_size, uint64_t slice_size, const std::string_view &data1, const std::string_view &data2);
  std::optional<std::pair<std::uint16_t, std::string_view>> parse_control_packet(const ENetPacket &packet);
  bool test_receive_ping_endpoints(bool session_id_pings);

  namespace fec {
    /**
     * @brief Return the production video FEC data-shard limit.
     *
     * @param percentage Recovery-shard percentage between 0 and 100.
     * @return Maximum data shards in one 8-bit Reed-Solomon block.
     */
    int max_data_shards(int percentage);
  }  // namespace fec
}  // namespace stream

/**
 * @brief Preserve the 8-bit shard limits for disabled, default, and maximum FEC.
 */
TEST(StreamFecTests, PreservesVideoShardLimits) {
  EXPECT_EQ(stream::fec::max_data_shards(0), 255);
  EXPECT_EQ(stream::fec::max_data_shards(20), 212);
  EXPECT_EQ(stream::fec::max_data_shards(100), 127);
}

/**
 * @brief Every supported FEC percentage fills the encoder without exceeding its shard limit.
 */
TEST(StreamFecTests, FitsDataAndRoundedParityWithinEncoderLimit) {
  for (int percentage = 1; percentage <= 100; ++percentage) {
    SCOPED_TRACE(percentage);
    const auto data_shards = stream::fec::max_data_shards(percentage);
    const auto parity_shards = (data_shards * percentage + 99) / 100;
    auto encoder = reed_solomon_new(data_shards, parity_shards);
    ASSERT_NE(encoder, nullptr);
    reed_solomon_release(encoder);

    const auto next_data_shards = data_shards + 1;
    const auto next_parity_shards = (next_data_shards * percentage + 99) / 100;
    EXPECT_GT(next_data_shards + next_parity_shards, RS8_DATA_SHARDS_MAX);
  }
}

TEST(StreamPingTests, KeepsLegacyAudioAndVideoSenderEndpointsSeparate) {
  for (int attempt = 0; attempt < 20; ++attempt) {
    ASSERT_TRUE(stream::test_receive_ping_endpoints(false)) << "Attempt " << attempt;
  }
}

TEST(StreamPingTests, KeepsSessionIdAudioAndVideoSenderEndpointsSeparate) {
  for (int attempt = 0; attempt < 20; ++attempt) {
    ASSERT_TRUE(stream::test_receive_ping_endpoints(true)) << "Attempt " << attempt;
  }
}

TEST(ConcatAndInsertTests, ConcatNoInsertionTest) {
  std::array<char, 2> b1 = {'a', 'b'};
  std::array<char, 3> b2 = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(0, 2, std::string_view {b1.data(), b1.size()}, std::string_view {b2.data(), b2.size()});
  auto expected = std::vector<uint8_t> {'a', 'b', 'c', 'd', 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ConcatAndInsertTests, ConcatLargeStrideTest) {
  std::array<char, 2> b1 = {'a', 'b'};
  std::array<char, 3> b2 = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(1, b1.size() + b2.size() + 1, std::string_view {b1.data(), b1.size()}, std::string_view {b2.data(), b2.size()});
  auto expected = std::vector<uint8_t> {0, 'a', 'b', 'c', 'd', 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ConcatAndInsertTests, ConcatSmallStrideTest) {
  std::array<char, 2> b1 = {'a', 'b'};
  std::array<char, 3> b2 = {'c', 'd', 'e'};
  auto res = stream::concat_and_insert(1, 1, std::string_view {b1.data(), b1.size()}, std::string_view {b2.data(), b2.size()});
  auto expected = std::vector<uint8_t> {0, 'a', 0, 'b', 0, 'c', 0, 'd', 0, 'e'};
  ASSERT_EQ(res, expected);
}

TEST(ControlPacketTests, RejectsZeroLengthPacket) {
  net::packet_t packet {enet_packet_create(nullptr, 0, 0)};

  ASSERT_NE(packet, nullptr);
  EXPECT_EQ(packet->data, nullptr);
  EXPECT_EQ(stream::parse_control_packet(*packet), std::nullopt);
}

TEST(ControlPacketTests, RejectsOneBytePacket) {
  const std::uint8_t data {0x06};
  net::packet_t packet {enet_packet_create(&data, sizeof(data), 0)};

  ASSERT_NE(packet, nullptr);
  EXPECT_EQ(stream::parse_control_packet(*packet), std::nullopt);
}

TEST(ControlPacketTests, AcceptsTypeWithoutPayload) {
  const std::array<std::uint8_t, 2> data {0x06, 0x02};
  net::packet_t packet {enet_packet_create(data.data(), data.size(), 0)};

  ASSERT_NE(packet, nullptr);
  auto message = stream::parse_control_packet(*packet);
  ASSERT_TRUE(message);
  EXPECT_EQ(message->first, 0x0206);
  EXPECT_TRUE(message->second.empty());
}

TEST(ControlPacketTests, AcceptsTypeAndPayload) {
  const std::array<std::uint8_t, 5> data {0x06, 0x02, 'a', 'b', 'c'};
  net::packet_t packet {enet_packet_create(data.data(), data.size(), 0)};

  ASSERT_NE(packet, nullptr);
  auto message = stream::parse_control_packet(*packet);
  ASSERT_TRUE(message);
  EXPECT_EQ(message->first, 0x0206);
  EXPECT_EQ(message->second, "abc");
}

namespace {
  /**
   * @brief Make a Moonlight FEC report with three missing data packets and enough parity for recovery.
   * @param frame Frame index encoded in big-endian order.
   * @param block Zero-based FEC block index.
   * @param block_count Number of FEC blocks in the frame.
   * @return Encoded control payload.
   */
  std::string fec_report(std::uint32_t frame, char block = 0, char block_count = 1) {
    using namespace std::string_literals;
    auto report =
      "\x00\x00\x00\x00"  // Frame index.
      "\x00\x14"  // Highest received sequence number.
      "\x00\x11"  // Next contiguous sequence number.
      "\x00\x01"  // Missing packets before the highest received sequence number.
      "\x00\x14"  // Total data packets.
      "\x00\x04"  // Total parity packets.
      "\x00\x11"  // Received data packets.
      "\x00\x03"  // Received parity packets.
      "\x14\x00\x01"s;  // FEC percentage, block index, and block count.
    report[0] = static_cast<char>(frame >> 24);
    report[1] = static_cast<char>(frame >> 16);
    report[2] = static_cast<char>(frame >> 8);
    report[3] = static_cast<char>(frame);
    report[19] = block;
    report[20] = block_count;
    return report;
  }
}  // namespace

TEST(ClientFecFeedbackTests, ClassifiesDeficitFromBigEndianDataAndParityCounts) {
  stream::client_fec_feedback_t feedback;

  const auto recovery_threshold_met = feedback.accept(fec_report(0x12345678));
  ASSERT_TRUE(recovery_threshold_met);
  EXPECT_EQ(recovery_threshold_met->missing_data_packets, 3);
  EXPECT_FALSE(recovery_threshold_met->insufficient_shards);

  auto report = fec_report(0x12345679);
  report[10] = 1;  // 276 data packets in a large block with FEC disabled.
  report[14] = 1;  // 273 received data packets.
  report[13] = report[17] = report[18] = 0;
  const auto recovery_threshold_not_met = feedback.accept(report);
  ASSERT_TRUE(recovery_threshold_not_met);
  EXPECT_EQ(recovery_threshold_not_met->missing_data_packets, 3);
  EXPECT_TRUE(recovery_threshold_not_met->insufficient_shards);
}

TEST(ClientFecFeedbackTests, RejectsInvalidReportsWithoutConsumingTheBlock) {
  stream::client_fec_feedback_t feedback;
  const auto valid = fec_report(123);
  for (std::size_t length = 0; length < valid.size(); ++length) {
    EXPECT_FALSE(feedback.accept(std::string_view {valid}.substr(0, length)));
  }
  EXPECT_FALSE(feedback.accept(valid + '\0'));
  EXPECT_FALSE(feedback.accept(fec_report(123, 0, 0)));
  EXPECT_FALSE(feedback.accept(fec_report(123, 0, 5)));
  EXPECT_FALSE(feedback.accept(fec_report(123, 1, 1)));

  auto report = valid;
  report[11] = report[15] = 0;
  EXPECT_FALSE(feedback.accept(report));
  report = valid;
  report[15] = 21;
  EXPECT_FALSE(feedback.accept(report));
  report = valid;
  report[17] = 5;
  EXPECT_FALSE(feedback.accept(report));
  EXPECT_TRUE(feedback.accept(valid));
}

TEST(ClientFecFeedbackTests, CountsEachBlockOnceAcrossUnsequencedReportsAndFrameWraparound) {
  stream::client_fec_feedback_t feedback;
  EXPECT_TRUE(feedback.accept(fec_report(0xFFFFFFFF, 1, 4)));
  EXPECT_TRUE(feedback.accept(fec_report(0)));
  EXPECT_FALSE(feedback.accept(fec_report(0xFFFFFFFF, 1, 4)));
  EXPECT_TRUE(feedback.accept(fec_report(0xFFFFFFFF, 3, 4)));
  EXPECT_TRUE(feedback.accept(fec_report(0xFFFFFFFE)));
  EXPECT_FALSE(feedback.accept(fec_report(0)));
}

TEST(ClientFecFeedbackTests, ExpiresFramesOutsideTheDeduplicationWindow) {
  stream::client_fec_feedback_t feedback;
  EXPECT_TRUE(feedback.accept(fec_report(100)));
  EXPECT_TRUE(feedback.accept(fec_report(355)));
  EXPECT_FALSE(feedback.accept(fec_report(100)));
  EXPECT_TRUE(feedback.accept(fec_report(356)));
  EXPECT_FALSE(feedback.accept(fec_report(100, 1, 2)));
  EXPECT_TRUE(feedback.accept(fec_report(612)));
  EXPECT_TRUE(feedback.accept(fec_report(611)));
  EXPECT_FALSE(feedback.accept(fec_report(356, 1, 2)));
}
