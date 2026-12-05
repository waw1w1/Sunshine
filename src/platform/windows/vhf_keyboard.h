/**
 * @file src/platform/windows/vhf_keyboard.h
 * @brief Windows VHF keyboard interface independent of the driver ABI.
 */
#pragma once

// standard includes
#include <cstdint>
#include <memory>

namespace platf::virtualhid {
  /** @brief A serialized, owned VHF keyboard connection. */
  struct vhf_keyboard {
    /** @brief Release the device and all held keys. */
    virtual ~vhf_keyboard() = default;
    /** @brief Submit a keyboard-page usage. A failure requires teardown before fallback. */
    virtual bool submit(std::uint16_t usage, bool pressed) = 0;
  };

  /** @brief Open the optional keyboard or return null when unavailable. */
  std::shared_ptr<vhf_keyboard> open_vhf_keyboard();

  /** @brief Convert a normalized Moonlight virtual key to USB page 7, returning zero for fallback. */
  std::uint16_t keyboard_usage(std::uint16_t key, bool extended);
}  // namespace platf::virtualhid
