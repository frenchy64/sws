// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_TempoMarkerTest.h"

namespace {

using FindPreviousTempoMarkerTest = TempoMarkerTest;

TEST_F(FindPreviousTempoMarkerTest, ReturnsLastMarkerBeforePosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindPreviousTempoMarker(5.0));
}

TEST_F(FindPreviousTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsBefore) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindPreviousTempoMarker(1.0));
}

}  // namespace
