/**
 * @file tests/unit/platform/windows/test_mtt_setup.cpp
 * @brief Check Super Screen installer ownership and package-name validation without modifying the host.
 */

// test includes
#include "../../../tests_common.h"

// local includes
#include "tools/mtt_setup_policy.h"

/** @brief Only a machine free of vendor settings, adapters and the reserved directory permits first installation. */
TEST(MttSetup, RequiresAnUnclaimedHost) {
  using namespace mtt_setup;
  EXPECT_EQ(classify(false, false, false, 0, false, false, false), disposition::create);
  EXPECT_EQ(classify(false, true, false, 0, false, false, false), disposition::conflict);
  EXPECT_EQ(classify(true, false, false, 0, false, false, false), disposition::conflict);
  EXPECT_EQ(classify(false, false, false, 1, false, false, false), disposition::conflict);
}

/** @brief Reinstall retains the exact receipt and may adopt the original empty-marker deployment. */
TEST(MttSetup, RetainsOnlyVerifiedDedicatedDevices) {
  using namespace mtt_setup;
  EXPECT_EQ(classify(true, true, true, 1, true, true, false), disposition::retain);
  EXPECT_EQ(classify(true, true, true, 1, true, false, true), disposition::adopt);
  EXPECT_EQ(classify(true, true, true, 1, true, false, false), disposition::conflict);
  EXPECT_EQ(classify(true, true, true, 2, true, true, false), disposition::conflict);
  EXPECT_EQ(classify(true, true, true, 1, false, true, false), disposition::conflict);
  EXPECT_EQ(classify(true, true, false, 1, true, true, false), disposition::conflict);
  EXPECT_EQ(classify(true, true, true, 0, true, true, false), disposition::conflict);
}

/** @brief Receipts cannot select other device families or redirect INF removal to arbitrary paths. */
TEST(MttSetup, AcceptsOnlyWindowsAllocatedIdentifiers) {
  EXPECT_TRUE(mtt_setup::instance_id("ROOT\\DISPLAY\\000A"));
  EXPECT_FALSE(mtt_setup::instance_id("ROOT\\DISPLAY\\000A\\child"));
  EXPECT_FALSE(mtt_setup::instance_id("ROOT\\DISPLAY\\000Z"));
  EXPECT_FALSE(mtt_setup::instance_id("PCI\\DISPLAY\\0000"));
  EXPECT_TRUE(mtt_setup::oem_inf("oem53.inf"));
  EXPECT_FALSE(mtt_setup::oem_inf("oem.inf"));
  EXPECT_FALSE(mtt_setup::oem_inf("oem53.sys"));
  EXPECT_FALSE(mtt_setup::oem_inf("oem/../0.inf"));
  EXPECT_FALSE(mtt_setup::oem_inf("../oem53.inf"));
}

/** @brief Repair reuses a complete staged package and restarts a private partial install while preserving foreign state. */
TEST(MttSetup, RecoversOnlyTheInterruptedPrivateTransaction) {
  using namespace mtt_setup;
  EXPECT_EQ(recover(true, 0, false, true), recovery::resume_staging);
  EXPECT_EQ(recover(true, 0, false, false), recovery::restart);
  EXPECT_EQ(recover(true, 1, true, false), recovery::restart);
  EXPECT_EQ(recover(true, 1, true, true), recovery::restart);
  EXPECT_EQ(recover(false, 0, false, true), recovery::conflict);
  EXPECT_EQ(recover(true, 1, false, false), recovery::conflict);
  EXPECT_EQ(recover(true, 2, true, false), recovery::conflict);
}
