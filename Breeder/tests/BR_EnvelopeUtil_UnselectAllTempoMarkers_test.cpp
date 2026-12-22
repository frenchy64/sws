// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <vector>

#include "BR_TempoMarkerTest.h"

namespace {

using testing::_;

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

}  // namespace
