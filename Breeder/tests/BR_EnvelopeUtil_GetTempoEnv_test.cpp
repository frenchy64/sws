// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::_;
using testing::Return;
using testing::StrEq;

using GetTempoEnvTest = MiscEnvelopeTest;

TEST_F(GetTempoEnvTest, LooksUpTempoMapOnMasterTrack) {
  MediaTrack* master = reinterpret_cast<MediaTrack*>(0x10);
  TrackEnvelope* tempo = reinterpret_cast<TrackEnvelope*>(0x20);
  EXPECT_CALL(reaper, CSurf_TrackFromID(0, false)).WillOnce(Return(master));
  EXPECT_CALL(reaper, GetTrackEnvelopeByName(master, StrEq("Tempo map")))
      .WillOnce(Return(tempo));

  EXPECT_EQ(tempo, GetTempoEnv());
}

TEST_F(GetTempoEnvTest, ReturnsNullWithoutTempoEnvelope) {
  EXPECT_EQ(nullptr, GetTempoEnv());
}

}  // namespace
