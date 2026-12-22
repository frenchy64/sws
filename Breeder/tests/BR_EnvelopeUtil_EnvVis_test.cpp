// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using EnvVisTest = MiscEnvelopeTest;

TEST_F(EnvVisTest, ReportsVisibleInLane) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "ACT 1\nVIS 1 1 1\nLANEHEIGHT 0 0\n";

  bool lane = false;
  EXPECT_TRUE(EnvVis(env, &lane));
  EXPECT_TRUE(lane);
}

TEST_F(EnvVisTest, ReportsVisibleOutsideLane) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "VIS 1 0 1\n";

  bool lane = true;
  EXPECT_TRUE(EnvVis(env, &lane));
  EXPECT_FALSE(lane);
}

TEST_F(EnvVisTest, ReportsHiddenEnvelope) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "VIS 0 1 1\n";

  bool lane = false;
  EXPECT_FALSE(EnvVis(env, &lane));
  EXPECT_TRUE(lane);
}

TEST_F(EnvVisTest, ReportsHiddenWithoutVisLine) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "ACT 1\n";

  bool lane = true;
  EXPECT_FALSE(EnvVis(env, &lane));
  EXPECT_FALSE(lane);
}

}  // namespace
