// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace {

TEST(CalculateTempoAtPositionTest, ReturnsStartBpmAtStartTime) {
  EXPECT_DOUBLE_EQ(100.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 0.0));
}

TEST(CalculateTempoAtPositionTest, ReturnsEndBpmAtEndTime) {
  EXPECT_DOUBLE_EQ(200.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 10.0));
}

TEST(CalculateTempoAtPositionTest, InterpolatesLinearlyBetweenPoints) {
  EXPECT_DOUBLE_EQ(150.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 5.0));
  EXPECT_DOUBLE_EQ(175.0,
                   CalculateTempoAtPosition(200.0, 100.0, 0.0, 4.0, 1.0));
}

TEST(CalculateTempoAtPositionTest, HandlesNonZeroStartTime) {
  EXPECT_DOUBLE_EQ(75.0, CalculateTempoAtPosition(60.0, 120.0, 2.0, 6.0, 3.0));
}

TEST(CalculateTempoAtPositionTest, ExtrapolatesBeyondEndTime) {
  EXPECT_DOUBLE_EQ(300.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 20.0));
}

}  // namespace
