/**
 * @file tests/unit/platform/windows/test_mtt_display.cpp
 * @brief Verify mode management for the dedicated MttVDD driver.
 */

// test includes
#include "../../../tests_common.h"

#ifdef _WIN32
  // standard includes
  #include <optional>
  #include <sstream>
  #include <stdexcept>

  // local includes
  #include "src/platform/windows/mtt_display.h"

namespace {
  using platf::super_screen::detail::release_mtt_adapter;
  using platf::super_screen::detail::update_mtt_mode;

  /** @brief Driver settings with an existing user mode, global rate, and unrelated options. */
  constexpr auto settings = R"(<vdd_settings><monitors><count>1</count></monitors>
<global><g_refresh_rate>120</g_refresh_rate></global>
<gpu><friendlyname>Vendor  GPU</friendlyname></gpu>
<resolutions><resolution><width>1920</width><height>1080</height><refresh_rate>59.94</refresh_rate><refresh_rate>75</refresh_rate></resolution></resolutions>
<options><!--retain this--><CustomEdid>false</CustomEdid></options></vdd_settings>)";
}  // namespace

/** @brief A missing present adapter requires complete absence verification during crash recovery. */
TEST(MttDisplay, ReleasesConclusivelyAbsentAdapterWithoutMutation) {
  static bool checked;
  checked = false;
  std::string error = "previous error";
  const auto no_present_adapter = []() -> std::optional<DWORD> {
    return std::nullopt;
  };
  const auto unexpected_disable = [](DWORD) {
    ADD_FAILURE() << "No adapter should be modified";
  };
  const auto confirm_absence = []() {
    checked = true;
  };
  EXPECT_TRUE(release_mtt_adapter(no_present_adapter, unexpected_disable, confirm_absence, error));
  EXPECT_TRUE(checked);
  EXPECT_TRUE(error.empty());

  const auto still_installed = []() {
    throw std::runtime_error("An unavailable MttVDD device is still installed");
  };
  EXPECT_FALSE(release_mtt_adapter(no_present_adapter, unexpected_disable, still_installed, error));
  EXPECT_EQ(error, "An unavailable MttVDD device is still installed");
}

/** @brief Failed identity checks cannot be reinterpreted as a missing adapter. */
TEST(MttDisplay, RejectsUnverifiedAdapterDuringRelease) {
  std::string error;
  const auto unexpected_disable = [](DWORD) {
    ADD_FAILURE() << "No adapter should be modified";
  };
  const auto unexpected_full_scan = []() {
    ADD_FAILURE() << "A failed lookup cannot prove absence";
  };
  const auto unreadable = []() -> std::optional<DWORD> {
    throw std::runtime_error("Device enumeration denied");
  };
  EXPECT_FALSE(release_mtt_adapter(unreadable, unexpected_disable, unexpected_full_scan, error));
  EXPECT_EQ(error, "Device enumeration denied");
  const auto unowned = []() -> std::optional<DWORD> {
    throw std::runtime_error("Device ownership does not match");
  };
  EXPECT_FALSE(release_mtt_adapter(unowned, unexpected_disable, unexpected_full_scan, error));
  EXPECT_EQ(error, "Device ownership does not match");
}

/** @brief Normal teardown disables only the owned device without scanning unrelated devices. */
TEST(MttDisplay, ReleasesOnlyTheVerifiedAdapter) {
  static DWORD disabled_node;
  disabled_node = 0;
  std::string error;
  const auto unexpected_full_scan = []() {
    ADD_FAILURE() << "Normal teardown only needs the owned adapter";
  };
  const auto owned = []() -> std::optional<DWORD> {
    return 37;
  };
  const auto disable_owned = [](DWORD node) {
    disabled_node = node;
  };
  EXPECT_TRUE(release_mtt_adapter(owned, disable_owned, unexpected_full_scan, error));
  EXPECT_EQ(disabled_node, DWORD {37});
  EXPECT_TRUE(error.empty());
  const auto denied = [](DWORD node) {
    EXPECT_EQ(node, DWORD {37});
    throw std::runtime_error("Device disable denied");
  };
  EXPECT_FALSE(release_mtt_adapter(owned, denied, unexpected_full_scan, error));
  EXPECT_EQ(error, "Device disable denied");
}

/** @brief Existing global refresh rates do not require a configuration write. */
TEST(MttDisplay, ReusesGlobalRateWithoutRewritingSettings) {
  std::istringstream input(settings);
  std::ostringstream output;
  EXPECT_FALSE(update_mtt_mode(input, output, 1920, 1080, 120));
  EXPECT_TRUE(output.str().empty());
  std::istringstream multiple(settings);
  EXPECT_FALSE(update_mtt_mode(multiple, output, 1920, 1080, 75));
  EXPECT_TRUE(output.str().empty());
}

/** @brief Rotation and refresh changes replace only the single Sunshine-owned mode. */
TEST(MttDisplay, ReplacesOnlyTheOwnedModeAndKeepsOptions) {
  std::istringstream input(settings);
  std::ostringstream landscape;
  ASSERT_TRUE(update_mtt_mode(input, landscape, 2400, 1080, 90));
  std::istringstream same(landscape.str());
  std::ostringstream unchanged;
  EXPECT_FALSE(update_mtt_mode(same, unchanged, 2400, 1080, 90));
  EXPECT_TRUE(unchanged.str().empty());

  std::istringstream previous(landscape.str());
  std::ostringstream portrait;
  ASSERT_TRUE(update_mtt_mode(previous, portrait, 1080, 2400, 144));
  const auto xml = portrait.str();
  EXPECT_NE(xml.find("<height>2400</height>"), std::string::npos);
  EXPECT_NE(xml.find("<refresh_rate>144</refresh_rate>"), std::string::npos);
  EXPECT_EQ(xml.find("<width>2400</width>"), std::string::npos);
  EXPECT_NE(xml.find("<refresh_rate>59.94</refresh_rate>"), std::string::npos);
  EXPECT_NE(xml.find("<friendlyname>Vendor  GPU</friendlyname>"), std::string::npos);
  EXPECT_NE(xml.find("<CustomEdid>false</CustomEdid>"), std::string::npos);
  EXPECT_NE(xml.find("<!--retain this-->"), std::string::npos);
}

/** @brief A joint-test build can reuse advertised timings without changing the installed driver XML. */
TEST(MttDisplay, JointTestOnlyAcceptsInstalledModes) {
  std::ostringstream output;
  std::istringstream existing(settings);
  EXPECT_FALSE(update_mtt_mode(existing, output, 1920, 1080, 120, false));
  std::istringstream missing(settings);
  EXPECT_THROW(update_mtt_mode(missing, output, 2772, 1272, 120, false), std::runtime_error);
  EXPECT_TRUE(output.str().empty());
}

/** @brief Ambiguous, damaged, and invalid configurations leave the output untouched. */
TEST(MttDisplay, RejectsInvalidModeOrConfiguration) {
  std::ostringstream output;
  std::istringstream multi("<vdd_settings><monitors><count>2</count></monitors></vdd_settings>");
  EXPECT_THROW(update_mtt_mode(multi, output, 1920, 1080, 60), std::exception);
  std::istringstream invalid("<vdd_settings>");
  EXPECT_THROW(update_mtt_mode(invalid, output, 1920, 1080, 60), std::exception);
  std::istringstream input(settings);
  EXPECT_THROW(update_mtt_mode(input, output, 0, 1080, 60), std::invalid_argument);
  EXPECT_THROW(update_mtt_mode(input, output, 1920, 0, 60), std::invalid_argument);
  EXPECT_THROW(update_mtt_mode(input, output, 1920, 1080, 0), std::invalid_argument);
  EXPECT_TRUE(output.str().empty());
}
#endif
