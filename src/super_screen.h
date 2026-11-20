/**
 * @file src/super_screen.h
 * @brief Session-scoped virtual display settings and platform operations.
 */
#pragma once

#include <filesystem>
#include <stop_token>
#include <string>

namespace super_screen {
  /** @brief Selects the source of the virtual display dimensions. */
  enum class mode_t {
    host,  ///< Match the host display.
    client,  ///< Match dimensions reported by the client.
    custom  ///< Use the user's requested dimensions.
  };

  /** @brief Validated settings for one virtual display. */
  struct request_t {
    mode_t mode;  ///< Dimension selection policy.
    int width;  ///< Width in pixels, ignored in host mode.
    int height;  ///< Height in pixels, ignored in host mode.
    int hz;  ///< Refresh rate in Hertz.
  };

  /** @brief Physical desktop recovery status after Super Screen teardown. */
  enum class restore_result_t {
    complete,  ///< Original layout is restored and the temporary adapter is off.
    physical_only,  ///< Physical capture is available while the original layout or cleanup remains pending.
    replacement_desktop,  ///< A verified physical desktop is available and the adapter is off while the full layout is pending.
    originals_missing,  ///< The locked original layout is valid, but none of its monitors is available.
    failed  ///< Physical capture has not been verified safe.
  };

  namespace backend {
    /** @brief Recover the physical desktop after an interrupted host process and initialize the snapshot path. */
    void recover(const std::filesystem::path &path);
    /** @brief Stop background layout recovery and wait for its worker before display teardown. */
    void stop_retry();
    /** @brief Return the verified GDI source name while an exclusive virtual display is active. */
    std::string capture_name();
    /** @brief Return whether the platform has a usable super screen driver. */
    bool available();
    /**
     * @brief Apply a display mode and attempt to preserve a previous virtual mode on failure.
     * @param request Requested virtual desktop settings.
     * @param stop Cancellation from the owning session.
     * @return True if the mode was verified and published.
     * @details The session must restore the desktop after a canceled transition or failed initial activation.
     */
    bool apply(const request_t &request, std::stop_token stop = {});
    /** @brief Restore physical capture and return the stage reached. */
    restore_result_t restore_state();
    /** @brief Retry a pending background recovery under the session registry's transition lock. */
    restore_result_t retry_restore();
    /** @brief Restore the original display topology and report whether restoration completed. */
    bool restore();
  }  // namespace backend
}  // namespace super_screen
