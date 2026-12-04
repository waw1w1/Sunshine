/**
 * @file src/video_repair.h
 * @brief Bounded, per-stream retransmission of already packetized video.
 */
#pragma once

// standard includes
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

// lib includes
#include <boost/endian/conversion.hpp>

namespace stream {
  /** @brief Hold recent wire datagrams only after the client opts in on encrypted control. */
  class video_repair_t {
  public:
    using clock = std::chrono::steady_clock;  ///< Cache and request clock.
    static constexpr std::uint16_t type = 0x5511;  ///< Client video repair bitmap.
    static constexpr auto lifetime = std::chrono::milliseconds(100);  ///< Maximum resend age.
    static constexpr size_t capacity = 4096;  ///< Maximum number of retained packet slots.

    /** @brief Cumulative per-session counts. A send does not imply successful recovery. */
    struct stats_t {
      std::uint64_t requested = 0;  ///< Packet bits requested, including repeats.
      std::uint64_t queued = 0;  ///< Requests admitted by the cache and budget.
      std::uint64_t sent = 0;  ///< Successful local sends.
      std::uint64_t failed = 0;  ///< Failed local sends.
      std::uint64_t expired = 0;  ///< Admitted packets that became too old.
    };

    /** @brief Check the fast path without taking a lock on legacy streams. */
    bool enabled() const {
      return active.load(std::memory_order_acquire);
    }

    /** @brief Cache an original datagram exactly as sent, including its optional encryption prefix. */
    void remember(std::uint16_t seq, std::string_view prefix, std::string_view data, clock::time_point now) {
      if (!enabled() || data.empty() || prefix.size() + data.size() > 2048) {
        return;
      }
      std::lock_guard lock {mutex};
      auto &slot = slots[seq % capacity];
      slot.seq = seq;
      slot.time = now;
      slot.attempts = 0;
      slot.bytes.assign(prefix);
      slot.bytes.append(data);
      // One repair per three original packets, allowing a short burst across frame boundaries.
      tokens = std::min(3u * 128, tokens + 1);
    }

    /** @brief Admit a client request for a 64-packet sequence range or a zero-mask opt-in. */
    bool request(std::string_view payload, clock::time_point now) {
      if (payload.size() != 12 || payload[0] != 1 || payload[1] != 0) {
        return false;
      }
      const auto *bytes = reinterpret_cast<const unsigned char *>(payload.data());
      const auto base = boost::endian::load_big_u16(bytes + 2);
      auto mask = boost::endian::load_big_u64(bytes + 4);
      if (!mask && base) {
        return false;
      }
      std::unique_lock lock {mutex};
      if (!enabled()) {
        slots.resize(capacity);
        active.store(true, std::memory_order_release);
      }
      counters.requested += std::popcount(mask);
      const auto before = pending.size();
      while (mask && tokens >= 3 && pending.size() < 128) {
        const auto seq = static_cast<std::uint16_t>(base + std::countr_zero(mask));
        mask &= mask - 1;
        auto &slot = slots[seq % capacity];
        if (slot.bytes.empty() || slot.seq != seq || now < slot.time || now - slot.time > lifetime || slot.attempts >= 2 || (slot.attempts && now - slot.last < std::chrono::milliseconds(4))) {
          continue;
        }
        ++slot.attempts;
        slot.last = now;
        tokens -= 3;
        pending.push_back({seq, slot.time});
        ++counters.queued;
      }
      if (pending.size() != before) {
        lock.unlock();
        ready.notify_one();
      }
      return true;
    }

    /** @brief Wait for requests outside the capture and control threads, releasing the lock before I/O. */
    template<class Sender>
    void run(std::stop_token stop, Sender send) {
      std::unique_lock lock {mutex};
      while (ready.wait(lock, stop, [&]() {
        return !pending.empty();
      })) {
        if (stop.stop_requested()) {
          break;
        }
        const auto item = pending.front();
        pending.pop_front();
        const auto &slot = slots[item.seq % capacity];
        if (slot.seq != item.seq || slot.time != item.time || clock::now() - item.time > lifetime) {
          ++counters.expired;
          continue;
        }
        const auto packet = slot.bytes;
        lock.unlock();
        const bool success = send(packet);
        lock.lock();
        ++(success ? counters.sent : counters.failed);
      }
    }

    /** @brief Read a consistent snapshot for the existing phone telemetry log. */
    stats_t stats() const {
      std::lock_guard lock {mutex};
      return counters;
    }

  private:
    /** @brief Sequence and original send time identify one slot generation. */
    struct key_t {
      std::uint16_t seq {};  ///< RTP sequence, modulo 65536.
      clock::time_point time {};  ///< Monotonic first transmission time.
    };

    /** @brief One reusable packet buffer and its retry history. */
    struct slot_t: key_t {
      std::string bytes;  ///< Complete original wire data.
      unsigned attempts = 0;  ///< Admitted requests for this packet.
      clock::time_point last {};  ///< Last admission for duplicate suppression.
    };

    std::atomic<bool> active {false};  ///< Set after successful opt-in.
    mutable std::mutex mutex;  ///< Serializes the sender, control and repair worker.
    std::condition_variable_any ready;  ///< Interruptible wakeup during shutdown.
    std::vector<slot_t> slots;  ///< Lazily allocated sequence ring.
    std::deque<key_t> pending;  ///< Bounded work queue with no payload copies.
    unsigned tokens = 192;  ///< Initial burst of 64 resends in thirds of a packet.
    stats_t counters;  ///< Statistics for this connection only.
  };
}  // namespace stream
