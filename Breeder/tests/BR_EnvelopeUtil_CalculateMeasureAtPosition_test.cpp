// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace {

// With constant tempo, measures = seconds * bpm / 240.
TEST(CalculateMeasureAtPositionTest, ConstantTempoIsTimeTimesBpmOver240) {
  EXPECT_DOUBLE_EQ(1.0, CalculateMeasureAtPosition(120.0, 120.0, 10.0, 2.0));
  EXPECT_DOUBLE_EQ(2.0, CalculateMeasureAtPosition(120.0, 120.0, 10.0, 4.0));
}

// Integral of the linear ramp 100 + 10t over [0, 10] divided by 240.
TEST(CalculateMeasureAtPositionTest, IntegratesLinearRamp) {
  EXPECT_DOUBLE_EQ(6.25, CalculateMeasureAtPosition(100.0, 200.0, 10.0, 10.0));
}

}  // namespace
