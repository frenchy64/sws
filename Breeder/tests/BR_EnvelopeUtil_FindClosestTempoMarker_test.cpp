// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_TempoMarkerTest.h"

namespace {

using FindClosestTempoMarkerTest = TempoMarkerTest;

TEST_F(FindClosestTempoMarkerTest, ReturnsPreviousMarkerWhenCloser) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindClosestTempoMarker(5.0));
}

TEST_F(FindClosestTempoMarkerTest, ReturnsNextMarkerWhenCloser) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindClosestTempoMarker(7.0));
}

TEST_F(FindClosestTempoMarkerTest, ReturnsFirstMarkerWhenBeforeAll) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(0, FindClosestTempoMarker(1.0));
}

TEST_F(FindClosestTempoMarkerTest, ReturnsLastMarkerWhenAfterAll) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindClosestTempoMarker(10.0));
}

}  // namespace
