// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_TempoMarkerTest.h"

namespace {

using testing::_;

using AverageProjTempoTest = TempoMarkerTest;

TEST_F(AverageProjTempoTest, UsesTempoAtStartWhenNoMarkers) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, 0.0, _, _, _))
      .WillOnce(
          [](ReaProject*, double, int*, int*, double* bpm) { *bpm = 90.0; });

  EXPECT_DOUBLE_EQ(90.0, AverageProjTempo());
}

// EndOfProject() is stubbed to 0 in SwsStubs.cpp, so the project length is
// the time of the last tempo marker.
TEST_F(AverageProjTempoTest, AveragesOverLengthOfLastMarker) {
  timePositions = {0.0, 4.0, 10.0};
  EXPECT_CALL(reaper, TimeMap_timeToQN(10.0)).WillOnce(testing::Return(12.0));

  EXPECT_DOUBLE_EQ(72.0, AverageProjTempo());
}

TEST_F(AverageProjTempoTest, FallsBackToLastMarkerTempoWhenLengthIsZero) {
  timePositions = {0.0};
  bpms = {140.0};

  EXPECT_DOUBLE_EQ(140.0, AverageProjTempo());
}

}  // namespace
