// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace {

TEST(CalculateMiddlePointTest, ConstantTempoPlacesMiddleAtHalfTime) {
  double middleTime = 0.0;
  double middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 2.0, 0.0, 4.0, 120.0, 120.0);

  EXPECT_NEAR(2.0, middleTime, 1e-9);
  EXPECT_NEAR(120.0, middleBpm, 1e-9);
}

// The middle point splits the measure count in half and its BPM matches the
// ramp.
TEST(CalculateMiddlePointTest, RampSplitsMeasureInHalf) {
  double middleTime = 0.0;
  double middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 6.25, 0.0, 10.0, 100.0, 200.0);

  EXPECT_NEAR(3.125, CalculateMeasureAtPosition(100.0, 200.0, 10.0, middleTime),
              1e-6);
  EXPECT_NEAR(CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, middleTime),
              middleBpm, 1e-6);
}

}  // namespace
