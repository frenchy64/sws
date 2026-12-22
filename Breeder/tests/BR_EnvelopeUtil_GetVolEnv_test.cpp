// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::Return;
using testing::StrEq;

using GetVolEnvTest = MiscEnvelopeTest;

TEST_F(GetVolEnvTest, LooksUpVolumeEnvelopeByName) {
  MediaTrack* track = reinterpret_cast<MediaTrack*>(0x10);
  TrackEnvelope* volume = reinterpret_cast<TrackEnvelope*>(0x20);
  EXPECT_CALL(reaper, GetTrackEnvelopeByName(track, StrEq("Volume")))
      .WillOnce(Return(volume));

  EXPECT_EQ(volume, GetVolEnv(track));
}

}  // namespace
