// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using GetEnvParentTest = TrackLayoutTest;

TEST_F(GetEnvParentTest, FindsTrackOwningEnvelope) {
  EXPECT_EQ(kTrack1, GetEnvParent(kTrack1EnvB));
}

TEST_F(GetEnvParentTest, FindsMasterTrackEnvelope) {
  EXPECT_EQ(kMaster, GetEnvParent(kMasterEnv));
}

TEST_F(GetEnvParentTest, ReturnsNullForUnknownEnvelope) {
  EXPECT_EQ(nullptr, GetEnvParent(reinterpret_cast<TrackEnvelope*>(0x999)));
}

}  // namespace
