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

TEST_F(FindPreviousTempoMarkerTest, ReturnsLastMarkerBeforePosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindPreviousTempoMarker(5.0));
}

TEST_F(FindPreviousTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsBefore) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindPreviousTempoMarker(1.0));
}

using FindNextTempoMarkerTest = TempoMarkerTest;

TEST_F(FindNextTempoMarkerTest, ReturnsFirstMarkerAfterPosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindNextTempoMarker(5.0));
}

TEST_F(FindNextTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsAfter) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindNextTempoMarker(5.0));
}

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

using AverageProjTempoTest = TempoMarkerTest;

TEST_F(AverageProjTempoTest, UsesTempoAtStartWhenNoMarkers) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, 0.0, _, _, _))
      .WillOnce(
          [](ReaProject*, double, int*, int*, double* bpm) { *bpm = 90.0; });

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

using GetProjectSettingsTempoTest = TempoMarkerTest;

TEST_F(GetProjectSettingsTempoTest,
       ReturnsBpmScaledToWholeNoteAndWritesSignature) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        *num = 3;
        *denom = 4;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });

  int num = 0;
  int den = 0;
  EXPECT_DOUBLE_EQ(120.0, GetProjectSettingsTempo(&num, &den));
  EXPECT_EQ(3, num);
  EXPECT_EQ(4, den);
}

TEST_F(GetProjectSettingsTempoTest, DenominatorEightHalvesWholeNoteTempo) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        *num = 6;
        *denom = 8;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });

  int num = 0;
  EXPECT_DOUBLE_EQ(60.0, GetProjectSettingsTempo(&num, nullptr));
  EXPECT_EQ(6, num);
}

TEST_F(GetProjectSettingsTempoTest, AcceptsNullOutputPointers) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce(
          [](ReaProject*, double, int*, int* denom, double*) { *denom = 4; });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 90.0; });

  EXPECT_DOUBLE_EQ(90.0, GetProjectSettingsTempo(nullptr, nullptr));
}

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
