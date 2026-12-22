// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <vector>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::_;
using testing::HasSubstr;

using ShowSendEnvelopesTest = AuxSendTest;

TEST_F(ShowSendEnvelopesTest, DoesNothingForTypesWithoutSendEnvelopes) {
  std::vector<MediaTrack*> tracks = {kSource};
  EXPECT_CALL(reaper, GetSetObjectState(_, _)).Times(0);

  EXPECT_FALSE(ShowSendEnvelopes(tracks, TEMPO));
}

TEST_F(ShowSendEnvelopesTest, AddsAuxVolumeEnvelopeToReceiveTrack) {
  std::vector<MediaTrack*> tracks = {kSource};

  EXPECT_TRUE(ShowSendEnvelopes(tracks, VOLUME));
  EXPECT_THAT(chunks[kReceive], HasSubstr("<AUXVOLENV\n"));
}

}  // namespace
