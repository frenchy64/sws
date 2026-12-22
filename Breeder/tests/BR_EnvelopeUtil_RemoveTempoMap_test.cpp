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

#include "BR_TempoMarkerTest.h"

namespace {

using testing::_;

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

}  // namespace
