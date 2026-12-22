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

using InitTempoMapTest = TempoMarkerTest;

TEST_F(InitTempoMapTest, InsertsDefaultMarkerWhenMapIsEmpty) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        if (num) *num = 4;
        if (denom) *denom = 4;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });
  EXPECT_CALL(reaper,
              SetTempoTimeSigMarker(_, -1, 0.0, -1, -1, 120.0, 0, 0, false))
      .WillOnce(testing::Return(true));

  InitTempoMap();
}

TEST_F(InitTempoMapTest, LeavesExistingMapUntouched) {
  timePositions = {0.0, 8.0};
  EXPECT_CALL(reaper, SetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
      .Times(0);

  InitTempoMap();
}

}  // namespace
