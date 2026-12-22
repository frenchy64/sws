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

MediaTrack* const kSendTrack = reinterpret_cast<MediaTrack*>(0x10);
TrackEnvelope* const kSendVolume = reinterpret_cast<TrackEnvelope*>(0x20);
TrackEnvelope* const kSendPan = reinterpret_cast<TrackEnvelope*>(0x21);

class SendEnvAutomationModeTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    MiscEnvelopeTest::SetUp();

    // I_SEND_IDX is 1-based, sendId 0 is the first send
    ON_CALL(reaper, CountTrackEnvelopes(kSendTrack)).WillByDefault(Return(2));
    ON_CALL(reaper, GetTrackEnvelope(kSendTrack, 0))
        .WillByDefault(Return(kSendVolume));
    ON_CALL(reaper, GetTrackEnvelope(kSendTrack, 1))
        .WillByDefault(Return(kSendPan));
    ON_CALL(reaper, GetEnvelopeInfo_Value(kSendVolume, StrEq("I_SEND_IDX")))
        .WillByDefault(Return(1));
    ON_CALL(reaper, GetEnvelopeInfo_Value(kSendPan, StrEq("I_SEND_IDX")))
        .WillByDefault(Return(2));
    envNames[kSendVolume] = "Send Volume";
    envNames[kSendPan] = "Send Pan";
  }
};

TEST_F(SendEnvAutomationModeTest, ReturnsSendAutomationMode) {
  ON_CALL(reaper, GetTrackSendInfo_Value(kSendTrack, 0, 0, StrEq("I_AUTOMODE")))
      .WillByDefault(Return(4));

  EXPECT_EQ(4, GetSendEnvEffectiveAutomationMode(kSendTrack, 0, VOLUME));
}

// A send mode of -1 means it follows the track's effective mode
TEST_F(SendEnvAutomationModeTest, FallsBackToTrackModeWhenSendFollowsTrack) {
  ON_CALL(reaper, GetTrackSendInfo_Value(kSendTrack, 0, 0, StrEq("I_AUTOMODE")))
      .WillByDefault(Return(-1));
  ON_CALL(reaper, GetGlobalAutomationOverride()).WillByDefault(Return(-1));
  ON_CALL(reaper, GetMediaTrackInfo_Value(kSendTrack, StrEq("I_AUTOMODE")))
      .WillByDefault(Return(2));

  EXPECT_EQ(2, GetSendEnvEffectiveAutomationMode(kSendTrack, 0, VOLUME));
}

TEST_F(SendEnvAutomationModeTest, ReturnsMinusOneWhenTypeHasNoSendEnvelope) {
  EXPECT_EQ(-1, GetSendEnvEffectiveAutomationMode(kSendTrack, 0, MUTE));
}

}  // namespace
