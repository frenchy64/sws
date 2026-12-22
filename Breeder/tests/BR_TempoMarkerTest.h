#pragma once

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <vector>

#include "ReaperApiMock.h"

// Shared fixture for BR_EnvelopeUtil tests that need a fake tempo map.
// Set timePositions/bpms before calling the function under test.
class TempoMarkerTest : public testing::Test {
 protected:
  void SetUp() override {
    using testing::_;

    ON_CALL(reaper, CountTempoTimeSigMarkers(_))
        .WillByDefault([this](ReaProject*) {
          return static_cast<int>(timePositions.size());
        });

    ON_CALL(reaper, GetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, int idx, double* timepos, int*,
                              double*, double* bpm, int*, int*, bool*) {
          if (idx < 0 || idx >= static_cast<int>(timePositions.size())) {
            return false;
          }
          if (timepos) *timepos = timePositions[idx];
          if (bpm) *bpm = idx < static_cast<int>(bpms.size()) ? bpms[idx] : 0.0;
          return true;
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  testing::NiceMock<ReaperApiMock> reaper;
  std::vector<double> timePositions;
  std::vector<double> bpms;
};
