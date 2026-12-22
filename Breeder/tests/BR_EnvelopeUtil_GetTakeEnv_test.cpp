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

using GetTakeEnvTest = MiscEnvelopeTest;

TEST_F(GetTakeEnvTest, LooksUpEnvelopeByTakeEnvelopeName) {
  MediaItem_Take* take = reinterpret_cast<MediaItem_Take*>(0x10);
  TrackEnvelope* volume = reinterpret_cast<TrackEnvelope*>(0x20);
  TrackEnvelope* pan = reinterpret_cast<TrackEnvelope*>(0x21);
  TrackEnvelope* mute = reinterpret_cast<TrackEnvelope*>(0x22);
  TrackEnvelope* pitch = reinterpret_cast<TrackEnvelope*>(0x23);
  EXPECT_CALL(reaper, GetTakeEnvelopeByName(take, StrEq("Volume")))
      .WillOnce(Return(volume));
  EXPECT_CALL(reaper, GetTakeEnvelopeByName(take, StrEq("Pan")))
      .WillOnce(Return(pan));
  EXPECT_CALL(reaper, GetTakeEnvelopeByName(take, StrEq("Mute")))
      .WillOnce(Return(mute));
  EXPECT_CALL(reaper, GetTakeEnvelopeByName(take, StrEq("Pitch")))
      .WillOnce(Return(pitch));

  EXPECT_EQ(volume, GetTakeEnv(take, VOLUME));
  EXPECT_EQ(pan, GetTakeEnv(take, PAN));
  EXPECT_EQ(mute, GetTakeEnv(take, MUTE));
  EXPECT_EQ(pitch, GetTakeEnv(take, PITCH));
}

TEST_F(GetTakeEnvTest, ReturnsNullForTypesWithoutTakeEnvelope) {
  MediaItem_Take* take = reinterpret_cast<MediaItem_Take*>(0x10);
  EXPECT_CALL(reaper, GetTakeEnvelopeByName(_, _)).Times(0);

  EXPECT_EQ(nullptr, GetTakeEnv(take, PLAYRATE));
}

}  // namespace
