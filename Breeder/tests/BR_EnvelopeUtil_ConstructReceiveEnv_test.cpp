// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::HasSubstr;

using ConstructReceiveEnvTest = MiscEnvelopeTest;

TEST_F(ConstructReceiveEnvTest, ReturnsEmptyForUnsupportedType) {
  EXPECT_EQ(0, ConstructReceiveEnv(PITCH, 0.5, false).GetLength());
}

TEST_F(ConstructReceiveEnvTest, BuildsAuxVolumeEnvelopeWithDefaults) {
  EXPECT_STREQ(
      "<AUXVOLENV\n"
      "ACT 1\n"
      "VIS 1 0 1\n"
      "LANEHEIGHT 0 0\n"
      "ARM 1\n"
      "DEFSHAPE 0 -1 -1\n"
      "PT 0.00000000 0.50000000 0\n"
      ">\n",
      ConstructReceiveEnv(VOLUME, 0.5, false).Get());
}

TEST_F(ConstructReceiveEnvTest, BuildsHardwarePanEnvelopeFromConfig) {
  configVars["defenvs"] = FAST_START << 16;
  configVars["defautomode"] = 1 << 9;
  configVars["envlanes"] = 1;
  configVars["volenvrange"] = 2;

  EXPECT_STREQ(
      "<HWPANENV\n"
      "ACT 1\n"
      "VIS 1 1 1\n"
      "LANEHEIGHT 0 0\n"
      "ARM 0\n"
      "DEFSHAPE 3 -1 -1\n"
      "VOLTYPE 1\n"
      "PT 0.00000000 0.25000000 3\n"
      ">\n",
      ConstructReceiveEnv(PAN, 0.25, true).Get());
}

TEST_F(ConstructReceiveEnvTest, MuteUsesSquareShapeRegardlessOfDefault) {
  configVars["defenvs"] = FAST_START << 16;

  WDL_FastString env = ConstructReceiveEnv(MUTE, 1.0, false);
  EXPECT_THAT(env.Get(), HasSubstr("<AUXMUTEENV\n"));
  EXPECT_THAT(env.Get(), HasSubstr("DEFSHAPE 1 -1 -1\n"));
  EXPECT_THAT(env.Get(), HasSubstr("PT 0.00000000 1.00000000 1\n"));
}

}  // namespace
