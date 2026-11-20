/**
 * @file src/stream_client_feedback.h
 * @brief Tracking for client-reported video FEC evidence on the control channel.
 */
#pragma once

// standard includes
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace stream {
  /**
   * @brief Evidence from one client-reported video FEC block.
   */
  struct client_fec_evidence_t {
    std::uint16_t missing_data_packets;  ///< Data packets missing when the client reported the block.
    bool insufficient_shards;  ///< Received data and parity together fell short of the recovery threshold.
  };

  /**
   * @brief Deduplicates possibly out-of-order FEC feedback within one session's control thread.
   */
  class client_fec_feedback_t {
  public:
    /**
     * @brief Read a Moonlight FEC report and classify its data deficit once per frame and block.
     * @param payload Payload after removal of the control message header.
     * @return Evidence for a new valid block, or no evidence for duplicates, stale reports, or invalid payloads.
     */
    std::optional<client_fec_evidence_t> accept(std::string_view payload) noexcept;

  private:
    std::array<std::uint8_t, 256> recent_blocks_ {};  ///< Received-block bitmasks for the newest 256 frame numbers.
    std::optional<std::uint32_t> newest_frame_;  ///< Most recent frame number in wraparound sequence order.
  };
}  // namespace stream
