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

using UpdateTempoTimelineTest = TempoMarkerTest;

TEST_F(UpdateTempoTimelineTest, RewritesFirstMarkerAndRefreshesTimeline) {
  EXPECT_CALL(reaper, GetTempoTimeSigMarker(_, 0, _, _, _, _, _, _, _))
      .WillOnce([](ReaProject*, int, double* timepos, int*, double*,
                   double* bpm, int* num, int* denom, bool* linear) {
        *timepos = 4.0;
        *bpm = 150.0;
        *num = 6;
        *denom = 8;
        *linear = true;
        return true;
      });
  EXPECT_CALL(reaper, SetTempoTimeSigMarker(nullptr, 0, 4.0, -1, -1.0, 150.0, 6,
                                            8, true))
      .WillOnce(testing::Return(true));
  EXPECT_CALL(reaper, UpdateTimeline()).Times(1);

  UpdateTempoTimeline();
}

}  // namespace
