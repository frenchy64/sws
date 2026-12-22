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

class TempoMarkerTest : public testing::Test {
 protected:
  void SetUp() override {
    ON_CALL(reaper, CountTempoTimeSigMarkers(_))
        .WillByDefault([this](ReaProject*) {
          return static_cast<int>(timePositions.size());
        });

    ON_CALL(reaper, GetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, int idx, double* timepos, int*,
                              double*, double* bpm, int*, int*, bool*) {
          if (idx < 0 || idx >= static_cast<int>(timePositions.size())) {
            return false;
          }
          if (timepos) *timepos = timePositions[idx];
          if (bpm) *bpm = idx < static_cast<int>(bpms.size()) ? bpms[idx] : 0.0;
          return true;
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  NiceMock<ReaperApiMock> reaper;
  std::vector<double> timePositions;
  std::vector<double> bpms;
};

using FindPreviousTempoMarkerTest = TempoMarkerTest;
using FindNextTempoMarkerTest = TempoMarkerTest;
using FindClosestTempoMarkerTest = TempoMarkerTest;
using FindTempoMarkerTest = TempoMarkerTest;

TEST_F(FindPreviousTempoMarkerTest, ReturnsLastMarkerBeforePosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindPreviousTempoMarker(5.0));
}

TEST_F(FindPreviousTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsBefore) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindPreviousTempoMarker(1.0));
}

TEST_F(FindNextTempoMarkerTest, ReturnsFirstMarkerAfterPosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindNextTempoMarker(5.0));
}

TEST_F(FindNextTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsAfter) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindNextTempoMarker(5.0));
}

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

using AverageProjTempoTest = TempoMarkerTest;

TEST_F(AverageProjTempoTest, UsesTempoAtStartWhenNoMarkers) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, 0.0, _, _, _))
      .WillOnce([](ReaProject*, double, int*, int*, double* bpm) {
        *bpm = 90.0;
      });

  EXPECT_DOUBLE_EQ(90.0, AverageProjTempo());
}

// EndOfProject() is stubbed to 0 in SwsStubs.cpp, so the project length is
// the time of the last tempo marker.
TEST_F(AverageProjTempoTest, AveragesOverLengthOfLastMarker) {
  timePositions = {0.0, 4.0, 10.0};
  EXPECT_CALL(reaper, TimeMap_timeToQN(10.0)).WillOnce(testing::Return(12.0));

  EXPECT_DOUBLE_EQ(72.0, AverageProjTempo());
}

TEST_F(AverageProjTempoTest, FallsBackToLastMarkerTempoWhenLengthIsZero) {
  timePositions = {0.0};
  bpms = {140.0};

  EXPECT_DOUBLE_EQ(140.0, AverageProjTempo());
}

}  // namespace
