// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <string>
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

// With constant tempo, measures = seconds * bpm / 240.
TEST(CalculateMeasureAtPositionTest, ConstantTempoIsTimeTimesBpmOver240) {
  EXPECT_DOUBLE_EQ(1.0, CalculateMeasureAtPosition(120.0, 120.0, 10.0, 2.0));
  EXPECT_DOUBLE_EQ(2.0, CalculateMeasureAtPosition(120.0, 120.0, 10.0, 4.0));
}

// Integral of the linear ramp 100 + 10t over [0, 10] divided by 240.
TEST(CalculateMeasureAtPositionTest, IntegratesLinearRamp) {
  EXPECT_DOUBLE_EQ(6.25, CalculateMeasureAtPosition(100.0, 200.0, 10.0, 10.0));
}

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

TEST(CalculateSplitMiddlePointsTest, EvenSplitAtConstantTempo) {
  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.5, 2.0, 0.0, 2.0,
                             4.0, 120.0, 120.0, 120.0);

  EXPECT_NEAR(1.0, time1, 1e-9);
  EXPECT_NEAR(3.0, time2, 1e-9);
  EXPECT_NEAR(120.0, bpm1, 1e-9);
  EXPECT_NEAR(120.0, bpm2, 1e-9);
}

TEST(CalculateSplitMiddlePointsTest, UnevenSplitAtConstantTempo) {
  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.25, 2.0, 0.0, 2.0,
                             4.0, 120.0, 120.0, 120.0);

  EXPECT_NEAR(1.5, time1, 1e-9);
  EXPECT_NEAR(2.5, time2, 1e-9);
  EXPECT_NEAR(120.0, bpm1, 1e-9);
  EXPECT_NEAR(120.0, bpm2, 1e-9);
}

// The first split point covers (1 - splitRatio) / 2 of the measure on the
// start-to-middle ramp.
TEST(CalculateSplitMiddlePointsTest, FirstPointCoversLeadingMeasureOnRamp) {
  double middleTime = 0.0, middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 6.25, 0.0, 10.0, 100.0, 200.0);

  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.5, 6.25, 0.0,
                             middleTime, 10.0, 100.0, middleBpm, 200.0);

  EXPECT_NEAR(6.25 * 0.25,
              CalculateMeasureAtPosition(100.0, middleBpm, middleTime, time1),
              1e-6);
  EXPECT_LT(time1, time2);
}

using InitTempoMapTest = TempoMarkerTest;

TEST_F(InitTempoMapTest, InsertsDefaultMarkerWhenMapIsEmpty) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        if (num) *num = 4;
        if (denom) *denom = 4;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });
  EXPECT_CALL(reaper,
              SetTempoTimeSigMarker(_, -1, 0.0, -1, -1, 120.0, 0, 0, false))
      .WillOnce(testing::Return(true));

  InitTempoMap();
}

TEST_F(InitTempoMapTest, LeavesExistingMapUntouched) {
  timePositions = {0.0, 8.0};
  EXPECT_CALL(reaper, SetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
      .Times(0);

  InitTempoMap();
}

using RemoveTempoMapTest = TempoMarkerTest;

// Chunk of the tempo envelope as REAPER reports it, with two points.
const char kTempoEnvChunk[] =
    "<TEMPOENVEX\n"
    "ACT 1 0\n"
    "VIS 1 0 1\n"
    "LANEHEIGHT 0 0\n"
    "ARM 0\n"
    "DEFSHAPE 0 -1 -1\n"
    "PT 0 120 0\n"
    "PT 8 140 0\n"
    ">\n";

TEST_F(RemoveTempoMapTest, DeletesAllPointsAndHidesEnvelope) {
  timePositions = {0.0, 8.0};
  bpms = {120.0, 140.0};

  TrackEnvelope* tempoEnv = reinterpret_cast<TrackEnvelope*>(0x1);
  ON_CALL(reaper, CSurf_TrackFromID(_, _))
      .WillByDefault(testing::Return(reinterpret_cast<MediaTrack*>(0x2)));
  ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
      .WillByDefault(testing::Return(tempoEnv));
  ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) {
    std::free(ptr);
  });

  std::string committed;
  EXPECT_CALL(reaper, GetSetObjectState(tempoEnv, _))
      .WillRepeatedly([&committed](void*, const char* str) -> char* {
        if (str[0] == '\0') return strdup(kTempoEnvChunk);
        committed = str;
        return nullptr;
      });
  EXPECT_CALL(reaper, UpdateTimeline()).Times(testing::AtLeast(1));

  RemoveTempoMap();

  EXPECT_EQ(std::string::npos, committed.find("PT "));
  EXPECT_NE(std::string::npos, committed.find("VIS 0 "));
}

using UnselectAllTempoMarkersTest = TempoMarkerTest;

TEST_F(UnselectAllTempoMarkersTest, DeselectsEveryTempoPoint) {
  TrackEnvelope* tempoEnv = reinterpret_cast<TrackEnvelope*>(0x1);
  ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
      .WillByDefault(testing::Return(tempoEnv));
  EXPECT_CALL(reaper, CountEnvelopePoints(tempoEnv))
      .WillRepeatedly(testing::Return(3));

  std::vector<int> selectedIdx;
  EXPECT_CALL(reaper, SetEnvelopePoint(tempoEnv, _, nullptr, nullptr, nullptr,
                                       nullptr, _, _))
      .WillRepeatedly([&selectedIdx](TrackEnvelope*, int idx, double*, double*,
                                     int*, double*, bool* sel, bool*) {
        EXPECT_FALSE(*sel);
        selectedIdx.push_back(idx);
        return true;
      });

  UnselectAllTempoMarkers();

  EXPECT_EQ((std::vector<int>{0, 1, 2}), selectedIdx);
}

TEST_F(UnselectAllTempoMarkersTest, DoesNothingWithoutTempoPoints) {
  TrackEnvelope* tempoEnv = reinterpret_cast<TrackEnvelope*>(0x1);
  ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
      .WillByDefault(testing::Return(tempoEnv));
  EXPECT_CALL(reaper, CountEnvelopePoints(tempoEnv))
      .WillOnce(testing::Return(0));
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);

  UnselectAllTempoMarkers();
}

using UpdateTempoTimelineTest = TempoMarkerTest;

TEST_F(UpdateTempoTimelineTest, RewritesFirstMarkerAndRefreshesTimeline) {
  EXPECT_CALL(reaper, GetTempoTimeSigMarker(_, 0, _, _, _, _, _, _, _))
      .WillOnce([](ReaProject*, int, double* timepos, int*, double*,
                   double* bpm, int* num, int* denom, bool* linear) {
        *timepos = 4.0;
        *bpm = 150.0;
        *num = 6;
        *denom = 8;
        *linear = true;
        return true;
      });
  EXPECT_CALL(reaper, SetTempoTimeSigMarker(nullptr, 0, 4.0, -1, -1.0, 150.0, 6,
                                            8, true))
      .WillOnce(testing::Return(true));
  EXPECT_CALL(reaper, UpdateTimeline()).Times(1);

  UpdateTempoTimeline();
}

}  // namespace
