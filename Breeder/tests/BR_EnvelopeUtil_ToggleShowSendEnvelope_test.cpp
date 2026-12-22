// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using testing::HasSubstr;
using testing::Return;

using ToggleShowSendEnvelopeTest = AuxSendTest;

TEST_F(ToggleShowSendEnvelopeTest, AddsAuxVolumeEnvelopeToReceiveTrack) {
  EXPECT_TRUE(ToggleShowSendEnvelope(kSource, 0, VOLUME));
  EXPECT_THAT(chunks[kReceive], HasSubstr("<AUXVOLENV\n"));
  EXPECT_THAT(chunks[kReceive], HasSubstr("AUXRECV 0 0 1"));
}

TEST_F(ToggleShowSendEnvelopeTest,
       LeavesReceiveTrackUntouchedForUnsupportedType) {
  const std::string before = chunks[kReceive];

  EXPECT_FALSE(ToggleShowSendEnvelope(kSource, 0, PITCH));
  EXPECT_EQ(before, chunks[kReceive]);
}

TEST_F(ToggleShowSendEnvelopeTest, ReturnsFalseWithoutReceiveTrack) {
  EXPECT_FALSE(ToggleShowSendEnvelope(kSource, 1, VOLUME));
}

TEST_F(ToggleShowSendEnvelopeTest, AddsHardwareOutputEnvelopeToSourceTrack) {
  ON_CALL(reaper, GetTrackNumSends(kSource, 1)).WillByDefault(Return(1));
  chunks[kSource] = "<TRACK\nHWOUT 0 0 1 0 0 0\n>\n";

  EXPECT_TRUE(ToggleShowSendEnvelope(kSource, 0, VOLUME));
  EXPECT_THAT(chunks[kSource], HasSubstr("<HWVOLENV\n"));
}

}  // namespace
