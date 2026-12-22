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

using GetEffectiveAutomationModeTest = MiscEnvelopeTest;

// Global override of -1 (none) or 5 (bypass) defers to the track's own mode
TEST_F(GetEffectiveAutomationModeTest, UsesTrackModeWithoutOverride) {
  MediaTrack* track = reinterpret_cast<MediaTrack*>(0x10);
  ON_CALL(reaper, GetGlobalAutomationOverride()).WillByDefault(Return(-1));
  EXPECT_CALL(reaper, GetMediaTrackInfo_Value(track, StrEq("I_AUTOMODE")))
      .WillOnce(Return(2));

  EXPECT_EQ(2, GetEffectiveAutomationMode(track));
}

TEST_F(GetEffectiveAutomationModeTest, UsesTrackModeWhenOverrideIsBypass) {
  MediaTrack* track = reinterpret_cast<MediaTrack*>(0x10);
  ON_CALL(reaper, GetGlobalAutomationOverride()).WillByDefault(Return(5));
  ON_CALL(reaper, GetMediaTrackInfo_Value(track, StrEq("I_AUTOMODE")))
      .WillByDefault(Return(3));

  EXPECT_EQ(3, GetEffectiveAutomationMode(track));
}

TEST_F(GetEffectiveAutomationModeTest, GlobalOverrideWinsOverTrackMode) {
  MediaTrack* track = reinterpret_cast<MediaTrack*>(0x10);
  ON_CALL(reaper, GetGlobalAutomationOverride()).WillByDefault(Return(1));
  EXPECT_CALL(reaper, GetMediaTrackInfo_Value(_, _)).Times(0);

  EXPECT_EQ(1, GetEffectiveAutomationMode(track));
}

}  // namespace
