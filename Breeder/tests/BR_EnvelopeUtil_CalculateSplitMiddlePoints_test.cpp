// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace {

TEST(CalculateSplitMiddlePointsTest, EvenSplitAtConstantTempo) {
  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.5, 2.0, 0.0, 2.0,
                             4.0, 120.0, 120.0, 120.0);

  EXPECT_NEAR(1.0, time1, 1e-9);
  EXPECT_NEAR(3.0, time2, 1e-9);
  EXPECT_NEAR(120.0, bpm1, 1e-9);
  EXPECT_NEAR(120.0, bpm2, 1e-9);
}

TEST(CalculateSplitMiddlePointsTest, UnevenSplitAtConstantTempo) {
  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.25, 2.0, 0.0, 2.0,
                             4.0, 120.0, 120.0, 120.0);

  EXPECT_NEAR(1.5, time1, 1e-9);
  EXPECT_NEAR(2.5, time2, 1e-9);
  EXPECT_NEAR(120.0, bpm1, 1e-9);
  EXPECT_NEAR(120.0, bpm2, 1e-9);
}

// The first split point covers (1 - splitRatio) / 2 of the measure on the
// start-to-middle ramp.
TEST(CalculateSplitMiddlePointsTest, FirstPointCoversLeadingMeasureOnRamp) {
  double middleTime = 0.0, middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 6.25, 0.0, 10.0, 100.0, 200.0);

  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.5, 6.25, 0.0,
                             middleTime, 10.0, 100.0, middleBpm, 200.0);

  EXPECT_NEAR(6.25 * 0.25,
              CalculateMeasureAtPosition(100.0, middleBpm, middleTime, time1),
              1e-6);
  EXPECT_LT(time1, time2);
}

}  // namespace
