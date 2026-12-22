// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_EnvelopeUtilMiscTest.h"
#include "Breeder/BR_EnvelopeUtil.h"

namespace {

using GetEnvTypeTest = MiscEnvelopeTest;

// Resolves the type of an envelope with the given name, isSend and isHwSend are
// written to the out-parameters
BR_EnvType TypeOf(MiscEnvelopeTest& test, const char* name, bool* isSend,
                  bool* isHwSend) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  test.envNames[env] = name;
  return GetEnvType(env, isSend, isHwSend);
}

TEST_F(GetEnvTypeTest, ResolvesTrackEnvelopes) {
  bool isSend = true, isHwSend = true;

  EXPECT_EQ(VOLUME, TypeOf(*this, "Volume", &isSend, &isHwSend));
  EXPECT_FALSE(isSend);
  EXPECT_FALSE(isHwSend);

  EXPECT_EQ(VOLUME_PREFX, TypeOf(*this, "Volume (Pre-FX)", &isSend, &isHwSend));
  EXPECT_EQ(WIDTH_PREFX, TypeOf(*this, "Width (Pre-FX)", &isSend, &isHwSend));
  EXPECT_EQ(TEMPO, TypeOf(*this, "Tempo map", &isSend, &isHwSend));
}

TEST_F(GetEnvTypeTest, ResolvesSendEnvelopes) {
  bool isSend = false, isHwSend = true;

  EXPECT_EQ(PAN, TypeOf(*this, "Send Pan", &isSend, &isHwSend));
  EXPECT_TRUE(isSend);
  EXPECT_FALSE(isHwSend);
}

TEST_F(GetEnvTypeTest, ResolvesHardwareSendEnvelopes) {
  bool isSend = true, isHwSend = false;

  EXPECT_EQ(MUTE,
            TypeOf(*this, "Audio Hardware Output: Mute", &isSend, &isHwSend));
  EXPECT_FALSE(isSend);
  EXPECT_TRUE(isHwSend);
}

TEST_F(GetEnvTypeTest, ResolvesTakeEnvelopes) {
  bool isSend = true, isHwSend = true;

  EXPECT_EQ(PITCH, TypeOf(*this, "Pitch", &isSend, &isHwSend));
  EXPECT_FALSE(isSend);
  EXPECT_FALSE(isHwSend);
}

TEST_F(GetEnvTypeTest, FallsBackToParameterForUnknownNames) {
  bool isSend = true, isHwSend = true;

  EXPECT_EQ(PARAMETER, TypeOf(*this, "ReaEQ: Gain", &isSend, &isHwSend));
  EXPECT_FALSE(isSend);
  EXPECT_FALSE(isHwSend);
}

}  // namespace
