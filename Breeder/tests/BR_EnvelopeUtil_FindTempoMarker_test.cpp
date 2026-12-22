// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_TempoMarkerTest.h"

namespace {

using FindTempoMarkerTest = TempoMarkerTest;

TEST_F(FindTempoMarkerTest, ReturnsMarkerWithinRange) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindTempoMarker(4.5, 1.0));
  EXPECT_EQ(2, FindTempoMarker(7.5, 1.0));
}

TEST_F(FindTempoMarkerTest, ReturnsNegativeOneWhenOutsideRange) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(-1, FindTempoMarker(6.0, 1.0));
}

TEST_F(FindTempoMarkerTest, ReturnsFirstMarkerWhenBeforeAllWithinRange) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(0, FindTempoMarker(1.5, 1.0));
}

TEST_F(FindTempoMarkerTest, ReturnsNegativeOneWithNoMarkers) {
  EXPECT_EQ(-1, FindTempoMarker(1.0, 1.0));
}

}  // namespace
