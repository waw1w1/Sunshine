/**
 * @file src/platform/windows/audio_restore.h
 * @brief Track default render roles changed for loopback audio capture.
 */
#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <utility>

namespace platf {
  class audio_control_t;
}

namespace platf::audio {
  /**
   * @brief Undo only successful role changes still pointing at the selected endpoint.
   */
  template<size_t Roles>
  struct default_routes_t {
    std::array<std::wstring, Roles> original {};  ///< Original ID for each owned role.
    std::wstring selected;  ///< Endpoint assigned by Sunshine.

    /** @brief Snapshot every role before changing any role and roll back partial failures at teardown. */
    bool assign(const std::wstring &id, auto read, auto write) {
      std::array<std::wstring, Roles> before;
      for (size_t role = 0; role < Roles; ++role) {
        before[role] = read(role);
      }
      selected = id;
      bool success = true;
      for (size_t role = 0; role < Roles; ++role) {
        if (!before[role].empty() && before[role] != id) {
          if (write(role, id)) {
            original[role] = std::move(before[role]);
          } else {
            success = false;
          }
        }
      }
      return success;
    }

    /** @brief Release owned roles, retaining failed restorations for a later retry. */
    bool restore(auto read, auto write) {
      bool complete = true;
      for (size_t role = 0; role < Roles; ++role) {
        if (original[role].empty()) {
          continue;
        }
        auto current = read(role);
        if (current.empty() || (current == selected && !write(role, original[role]))) {
          complete = false;
        } else {
          original[role].clear();
        }
      }
      return complete;
    }
  };

  /** @brief Restore Windows routes and optionally mute the resulting default playback endpoint. */
  bool finish_capture(platf::audio_control_t &control, bool mute);
}  // namespace platf::audio
