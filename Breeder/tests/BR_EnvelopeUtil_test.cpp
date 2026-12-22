// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <vector>

#include "ReaperApiMock.h"

using testing::_;
using testing::NiceMock;

namespace {

class FindPreviousTempoMarkerTest : public testing::Test {
 protected:
  void SetUp() override {
    ON_CALL(reaper, CountTempoTimeSigMarkers(_))
        .WillByDefault([this](ReaProject*) {
          return static_cast<int>(timePositions.size());
        });

    ON_CALL(reaper, GetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, int idx, double* timepos, int*,
                              double*, double*, int*, int*, bool*) {
          if (idx < 0 || idx >= static_cast<int>(timePositions.size())) {
            return false;
          }
          if (timepos) *timepos = timePositions[idx];
          return true;
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  NiceMock<ReaperApiMock> reaper;
  std::vector<double> timePositions;
};

TEST_F(FindPreviousTempoMarkerTest, ReturnsLastMarkerBeforePosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindPreviousTempoMarker(5.0));
}

TEST_F(FindPreviousTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsBefore) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindPreviousTempoMarker(1.0));
}

}  // namespace
