// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using GetEnvIdTest = TrackLayoutTest;

TEST_F(GetEnvIdTest, ReturnsIndexWithinGivenParent) {
  EXPECT_EQ(1, GetEnvId(kTrack1EnvB, kTrack1));
}

TEST_F(GetEnvIdTest, ReturnsMinusOneWhenNotInGivenParent) {
  EXPECT_EQ(-1, GetEnvId(kTrack1EnvB, kTrack0));
}

TEST_F(GetEnvIdTest, ResolvesParentWhenNotGiven) {
  EXPECT_EQ(1, GetEnvId(kTrack1EnvB));
}

}  // namespace
