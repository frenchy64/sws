// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "Breeder/BR_EnvelopeUtil.h"

namespace {

TEST(CalculatePositionAtMeasureTest, ConstantTempoIsMeasureTimes240OverBpm) {
  EXPECT_DOUBLE_EQ(2.0, CalculatePositionAtMeasure(120.0, 120.0, 10.0, 1.0));
}

TEST(CalculatePositionAtMeasureTest, InvertsLinearRamp) {
  EXPECT_NEAR(10.0, CalculatePositionAtMeasure(100.0, 200.0, 10.0, 6.25), 1e-9);
}

TEST(CalculatePositionAtMeasureTest, RoundTripsWithMeasureAtPosition) {
  double measure = CalculateMeasureAtPosition(90.0, 150.0, 8.0, 5.0);
  EXPECT_NEAR(5.0, CalculatePositionAtMeasure(90.0, 150.0, 8.0, measure), 1e-9);
}

}  // namespace
