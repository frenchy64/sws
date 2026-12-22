// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "BR_TempoMarkerTest.h"

namespace {

using testing::_;

using GetProjectSettingsTempoTest = TempoMarkerTest;

TEST_F(GetProjectSettingsTempoTest,
       ReturnsBpmScaledToWholeNoteAndWritesSignature) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        *num = 3;
        *denom = 4;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });

  int num = 0;
  int den = 0;
  EXPECT_DOUBLE_EQ(120.0, GetProjectSettingsTempo(&num, &den));
  EXPECT_EQ(3, num);
  EXPECT_EQ(4, den);
}

TEST_F(GetProjectSettingsTempoTest, DenominatorEightHalvesWholeNoteTempo) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        *num = 6;
        *denom = 8;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });

  int num = 0;
  EXPECT_DOUBLE_EQ(60.0, GetProjectSettingsTempo(&num, nullptr));
  EXPECT_EQ(6, num);
}

TEST_F(GetProjectSettingsTempoTest, AcceptsNullOutputPointers) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce(
          [](ReaProject*, double, int*, int* denom, double*) { *denom = 4; });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 90.0; });

  EXPECT_DOUBLE_EQ(90.0, GetProjectSettingsTempo(nullptr, nullptr));
}

}  // namespace
