// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_EnvelopeUtil.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "ReaperApiMock.h"
#include "SharedStubs.h"
// Fixtures and fake REAPER state shared by the test sections below. Each
// section lives in its own namespace, so helper names never collide.
namespace {

// Shared fixture for the Miscellaneous section of BR_EnvelopeUtil.h. Track and
// envelope state lives in `chunks`: GetSetObjectState/GetSetEnvelopeState with
// an empty string is a read, a non-empty one is a write.
class MiscEnvelopeTest : public testing::Test {
 protected:
  void SetUp() override {
    using testing::_;

    ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) {
      std::free(ptr);
    });

    ON_CALL(reaper, GetSetObjectState(_, _))
        .WillByDefault([this](void* obj, const char* str) -> char* {
          if (str && *str != '\0') {
            chunks[obj] = str;
            return nullptr;
          }
          return Copy(chunks[obj]);
        });

    ON_CALL(reaper, GetSetEnvelopeState(_, _, _))
        .WillByDefault([this](TrackEnvelope* env, char* buf, int size) {
          std::strncpy(buf, chunks[env].c_str(), size - 1);
          buf[size - 1] = '\0';
          return true;
        });

    ON_CALL(reaper, GetEnvelopeName(_, _, _))
        .WillByDefault([this](TrackEnvelope* env, char* buf, int size) {
          std::strncpy(buf, envNames[env].c_str(), size - 1);
          buf[size - 1] = '\0';
          return true;
        });

    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          auto it = configVars.find(name);
          if (it == configVars.end()) {
            *size = 0;
            return nullptr;
          }
          *size = sizeof(int);
          return &it->second;
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  static char* Copy(const std::string& str) {
    char* copy = static_cast<char*>(std::malloc(str.size() + 1));
    std::memcpy(copy, str.c_str(), str.size() + 1);
    return copy;
  }

 public:
  testing::NiceMock<ReaperApiMock> reaper;
  std::map<std::string, int> configVars;
  std::map<const void*, std::string> chunks;
  std::map<const void*, std::string> envNames;
};

// Project with a master track (envelope kMasterEnv) and two tracks, the second
// of which owns kTrack1EnvA and kTrack1EnvB.
MediaTrack* const kMaster = reinterpret_cast<MediaTrack*>(0x100);
MediaTrack* const kTrack0 = reinterpret_cast<MediaTrack*>(0x101);
MediaTrack* const kTrack1 = reinterpret_cast<MediaTrack*>(0x102);
TrackEnvelope* const kMasterEnv = reinterpret_cast<TrackEnvelope*>(0x200);
TrackEnvelope* const kTrack1EnvA = reinterpret_cast<TrackEnvelope*>(0x201);
TrackEnvelope* const kTrack1EnvB = reinterpret_cast<TrackEnvelope*>(0x202);

class TrackLayoutTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    using testing::_;
    using testing::Return;

    MiscEnvelopeTest::SetUp();

    ON_CALL(reaper, CountTracks(_)).WillByDefault(Return(2));
    ON_CALL(reaper, GetMasterTrack(_)).WillByDefault(Return(kMaster));
    ON_CALL(reaper, GetTrack(_, 0)).WillByDefault(Return(kTrack0));
    ON_CALL(reaper, GetTrack(_, 1)).WillByDefault(Return(kTrack1));
    ON_CALL(reaper, CountTrackEnvelopes(kMaster)).WillByDefault(Return(1));
    ON_CALL(reaper, GetTrackEnvelope(kMaster, 0))
        .WillByDefault(Return(kMasterEnv));
    ON_CALL(reaper, CountTrackEnvelopes(kTrack1)).WillByDefault(Return(2));
    ON_CALL(reaper, GetTrackEnvelope(kTrack1, 0))
        .WillByDefault(Return(kTrack1EnvA));
    ON_CALL(reaper, GetTrackEnvelope(kTrack1, 1))
        .WillByDefault(Return(kTrack1EnvB));
  }
};

MediaTrack* const kSource = reinterpret_cast<MediaTrack*>(0x400);
MediaTrack* const kReceive = reinterpret_cast<MediaTrack*>(0x401);

// kSource (track 1) sends to kReceive (track 2) through one aux send, the
// receive track has the matching AUXRECV line and no send envelopes.
class AuxSendTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    using testing::_;
    using testing::Return;
    using testing::StrEq;

    MiscEnvelopeTest::SetUp();

    ON_CALL(reaper, CSurf_TrackToID(kSource, _)).WillByDefault(Return(1));
    ON_CALL(reaper, GetTrackNumSends(kSource, 0)).WillByDefault(Return(1));
    ON_CALL(reaper, GetSetTrackSendInfo(kSource, 0, 0, StrEq("P_DESTTRACK"), _))
        .WillByDefault(Return(kReceive));
    chunks[kReceive] = "<TRACK\nAUXRECV 0 0 1 0 0 0 0 0\n>\n";
  }
};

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

}  // namespace

namespace EnvelopeCommit_tests {

using testing::_;
using testing::DoubleEq;
using testing::InSequence;
using testing::Mock;
using testing::NiceMock;
using testing::Pointee;
using testing::Truly;

TrackEnvelope* const kEnvelope = reinterpret_cast<TrackEnvelope*>(0x1000);

struct FakePoint {
  double time;
  double value;
  int shape;
  double bezier;
  bool selected;
};

// Empty chunk passed to GetSetObjectState is a read, a non-empty one is a write
bool IsChunkRead(const char* chunk) { return chunk && *chunk == '\0'; }

// Non-empty chunk passed to GetSetObjectState is a write, an empty one is a
// read
bool IsChunkWrite(const char* chunk) { return chunk && *chunk != '\0'; }

class BrEnvelopeCommitTest : public testing::Test {
 protected:
  void SetUp() override {
    points = {
        {0.0, 0.1, 0, 0.0, false},
        {1.0, 0.2, 0, 0.0, false},
        {2.0, 0.3, 0, 0.0, false},
    };
    SetConfigVar(configVars, "envclicksegmode", 0);
    SetConfigVar(configVars, "pooledenvs", 0);
    readChunk = ReadChunk();

    ON_CALL(reaper, CountEnvelopePoints(_))
        .WillByDefault(
            [this](TrackEnvelope*) { return static_cast<int>(points.size()); });

    ON_CALL(reaper, GetEnvelopePoint(_, _, _, _, _, _, _))
        .WillByDefault([this](TrackEnvelope*, int idx, double* time,
                              double* value, int* shape, double* bezier,
                              bool* selected) {
          if (idx < 0 || idx >= static_cast<int>(points.size())) return false;
          const FakePoint& p = points[idx];
          if (time) *time = p.time;
          if (value) *value = p.value;
          if (shape) *shape = p.shape;
          if (bezier) *bezier = p.bezier;
          if (selected) *selected = p.selected;
          return true;
        });

    ON_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _))
        .WillByDefault([this](TrackEnvelope*, int idx, double* time,
                              double* value, int* shape, double* bezier,
                              bool* selected, bool*) {
          if (idx < 0 || idx >= static_cast<int>(points.size())) return false;
          configSeenByWrites.push_back(
              {configVars["envclicksegmode"], configVars["pooledenvs"]});
          FakePoint& p = points[idx];
          if (time) p.time = *time;
          if (value) p.value = *value;
          if (shape) p.shape = *shape;
          if (bezier) p.bezier = *bezier;
          if (selected) p.selected = *selected;
          return true;
        });

    ON_CALL(reaper, InsertEnvelopePoint(_, _, _, _, _, _, _))
        .WillByDefault([this](TrackEnvelope*, double time, double value,
                              int shape, double bezier, bool selected, bool*) {
          points.push_back({time, value, shape, bezier, selected});
          return true;
        });

    ON_CALL(reaper, DeleteEnvelopePointRange(_, _, _))
        .WillByDefault([this](TrackEnvelope*, double start, double end) {
          points.erase(std::remove_if(points.begin(), points.end(),
                                      [&](const FakePoint& p) {
                                        return p.time >= start && p.time <= end;
                                      }),
                       points.end());
          return true;
        });

    ON_CALL(reaper, Envelope_SortPoints(_))
        .WillByDefault([this](TrackEnvelope*) {
          std::stable_sort(points.begin(), points.end(),
                           [](const FakePoint& a, const FakePoint& b) {
                             return a.time < b.time;
                           });
          return true;
        });

    ON_CALL(reaper, GetSetObjectState(_, _))
        .WillByDefault([this](void*, const char* chunk) -> char* {
          if (chunk && *chunk == '\0') {
            // REAPER hands ownership of the returned buffer to the caller
            // (released with FreeHeapPtr)
            char* copy = static_cast<char*>(malloc(readChunk.size() + 1));
            memcpy(copy, readChunk.c_str(), readChunk.size() + 1);
            return copy;
          }
          return nullptr;
        });

    ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) { free(ptr); });

    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          if (size) *size = sizeof(int);
          return &configVars[name];
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  // Chunk returned when the envelope state is read, mirroring the properties
  // REAPER reports
  std::string ReadChunk() const {
    return std::string("<VOLENV\n") + "ACT 0 -1\n" + "VIS 1 0 1\n" +
           "LANEHEIGHT 0 0\n" + "ARM 0\n" + "DEFSHAPE 0 -1 -1\n" +
           "PT 0 0.1 0 0 0 0 0\n" + ">";
  }

  NiceMock<ReaperApiMock> reaper;
  std::vector<FakePoint> points;
  ConfigVarMap configVars;
  std::vector<std::pair<int, int>>
      configSeenByWrites;  // (envclicksegmode, pooledenvs) at each point write
  std::string readChunk;
};

TEST_F(BrEnvelopeCommitTest,
       MovingAPointAndCommittingWritesAllPointsThroughTheReaperApi) {
  BR_Envelope envelope(kEnvelope);

  double newTime = 1.5;
  ASSERT_TRUE(envelope.SetPoint(1, &newTime, nullptr, nullptr, nullptr));

  {
    InSequence seq;
    EXPECT_CALL(reaper, PreventUIRefresh(1));
    EXPECT_CALL(reaper, SetEnvelopePoint(kEnvelope, 0, Pointee(DoubleEq(0.0)),
                                         Pointee(DoubleEq(0.1)), _, _,
                                         Pointee(false), Pointee(true)));
    EXPECT_CALL(reaper, SetEnvelopePoint(kEnvelope, 1, Pointee(DoubleEq(1.5)),
                                         Pointee(DoubleEq(0.2)), _, _,
                                         Pointee(false), Pointee(true)));
    EXPECT_CALL(reaper, SetEnvelopePoint(kEnvelope, 2, Pointee(DoubleEq(2.0)),
                                         Pointee(DoubleEq(0.3)), _, _,
                                         Pointee(false), Pointee(true)));
    EXPECT_CALL(reaper, Envelope_SortPoints(kEnvelope));
    EXPECT_CALL(reaper, PreventUIRefresh(-1));
    EXPECT_CALL(reaper, UpdateArrange());
    EXPECT_TRUE(envelope.Commit());
  }

  ASSERT_EQ(3u, points.size());
  EXPECT_DOUBLE_EQ(1.5, points[1].time);
}

TEST_F(BrEnvelopeCommitTest, CommitWithoutEditsDoesNothing) {
  BR_Envelope envelope(kEnvelope);

  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);
  EXPECT_CALL(reaper, PreventUIRefresh(_)).Times(0);
  EXPECT_CALL(reaper, UpdateArrange()).Times(0);
  EXPECT_FALSE(envelope.Commit());
}

TEST_F(BrEnvelopeCommitTest, SecondCommitAfterAWriteDoesNothing) {
  BR_Envelope envelope(kEnvelope);

  double newTime = 1.5;
  ASSERT_TRUE(envelope.SetPoint(1, &newTime, nullptr, nullptr, nullptr));
  ASSERT_TRUE(envelope.Commit());

  Mock::VerifyAndClearExpectations(&reaper);
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);
  EXPECT_CALL(reaper, UpdateArrange()).Times(0);
  EXPECT_FALSE(envelope.Commit());
}

TEST_F(BrEnvelopeCommitTest, LockedEnvelopeDefersTheWriteUntilUnlocked) {
  BR_Envelope envelope(kEnvelope);

  double newTime = 1.5;
  ASSERT_TRUE(envelope.SetPoint(1, &newTime, nullptr, nullptr, nullptr));

  SetEnvelopesLocked(configVars, true);
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);
  EXPECT_CALL(reaper, UpdateArrange()).Times(0);
  EXPECT_FALSE(envelope.Commit());
  Mock::VerifyAndClearExpectations(&reaper);

  SetEnvelopesLocked(configVars, false);
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(3);
  EXPECT_CALL(reaper, UpdateArrange()).Times(1);
  EXPECT_TRUE(envelope.Commit());
  EXPECT_DOUBLE_EQ(1.5, points[1].time);
}

TEST_F(BrEnvelopeCommitTest,
       ForcedCommitRewritesThePropertiesChunkWithoutEdits) {
  BR_Envelope envelope(kEnvelope);

  EXPECT_CALL(reaper, GetSetObjectState(_, Truly(IsChunkRead)))
      .Times(testing::AnyNumber());
  EXPECT_CALL(reaper, GetSetObjectState(_, Truly(IsChunkWrite))).Times(1);
  EXPECT_TRUE(envelope.Commit(true));
}

TEST_F(BrEnvelopeCommitTest,
       ArmingAnEnvelopeWritesTheChunkWithFirstPointBeforeOtherPoints) {
  BR_Envelope envelope(kEnvelope);

  envelope.SetArmed(true);

  {
    InSequence seq;
    EXPECT_CALL(reaper, GetSetObjectState(
                            kEnvelope, Truly([](const char* chunk) {
                              return IsChunkWrite(chunk) &&
                                     std::strstr(chunk, "ARM 1") != nullptr;
                            })))
        .Times(1);
    EXPECT_CALL(reaper, SetEnvelopePoint(kEnvelope, 1, _, _, _, _, _, _))
        .Times(1);
    EXPECT_CALL(reaper, SetEnvelopePoint(kEnvelope, 2, _, _, _, _, _, _))
        .Times(1);
    EXPECT_CALL(reaper, SetEnvelopePoint(kEnvelope, 0, _, _, _, _, _, _))
        .Times(0);
    EXPECT_TRUE(envelope.Commit());
  }
}

TEST_F(
    BrEnvelopeCommitTest,
    CommitOverridesClickSegmentAndPooledEnvConfigDuringWritesAndRestoresThem) {
  SetConfigVar(configVars, "envclicksegmode", 0x41);  // bits 0 and 6
  SetConfigVar(configVars, "pooledenvs", 0xF);
  BR_Envelope envelope(kEnvelope);

  double newTime = 1.5;
  ASSERT_TRUE(envelope.SetPoint(1, &newTime, nullptr, nullptr, nullptr));
  ASSERT_TRUE(envelope.Commit());

  ASSERT_EQ(3u, configSeenByWrites.size());
  for (const auto& seen : configSeenByWrites) {
    EXPECT_EQ(0x01, seen.first);   // bit 6 cleared
    EXPECT_EQ(0x03, seen.second);  // bits 2 and 3 cleared
  }
  EXPECT_EQ(0x41, configVars["envclicksegmode"]);
  EXPECT_EQ(0xF, configVars["pooledenvs"]);
}

}  // namespace EnvelopeCommit_tests

namespace AverageProjTempo_tests {

using testing::_;

using AverageProjTempoTest = TempoMarkerTest;

TEST_F(AverageProjTempoTest, UsesTempoAtStartWhenNoMarkers) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, 0.0, _, _, _))
      .WillOnce(
          [](ReaProject*, double, int*, int*, double* bpm) { *bpm = 90.0; });

  EXPECT_DOUBLE_EQ(90.0, AverageProjTempo());
}

// EndOfProject() is stubbed to 0 in SwsStubs.cpp, so the project length is
// the time of the last tempo marker.
TEST_F(AverageProjTempoTest, AveragesOverLengthOfLastMarker) {
  timePositions = {0.0, 4.0, 10.0};
  EXPECT_CALL(reaper, TimeMap_timeToQN(10.0)).WillOnce(testing::Return(12.0));

  EXPECT_DOUBLE_EQ(72.0, AverageProjTempo());
}

TEST_F(AverageProjTempoTest, FallsBackToLastMarkerTempoWhenLengthIsZero) {
  timePositions = {0.0};
  bpms = {140.0};

  EXPECT_DOUBLE_EQ(140.0, AverageProjTempo());
}

}  // namespace AverageProjTempo_tests

namespace CalculateMeasureAtPosition_tests {

// With constant tempo, measures = seconds * bpm / 240.
TEST(CalculateMeasureAtPositionTest, ConstantTempoIsTimeTimesBpmOver240) {
  EXPECT_DOUBLE_EQ(1.0, CalculateMeasureAtPosition(120.0, 120.0, 10.0, 2.0));
  EXPECT_DOUBLE_EQ(2.0, CalculateMeasureAtPosition(120.0, 120.0, 10.0, 4.0));
}

// Integral of the linear ramp 100 + 10t over [0, 10] divided by 240.
TEST(CalculateMeasureAtPositionTest, IntegratesLinearRamp) {
  EXPECT_DOUBLE_EQ(6.25, CalculateMeasureAtPosition(100.0, 200.0, 10.0, 10.0));
}

}  // namespace CalculateMeasureAtPosition_tests

namespace CalculateMiddlePoint_tests {

TEST(CalculateMiddlePointTest, ConstantTempoPlacesMiddleAtHalfTime) {
  double middleTime = 0.0;
  double middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 2.0, 0.0, 4.0, 120.0, 120.0);

  EXPECT_NEAR(2.0, middleTime, 1e-9);
  EXPECT_NEAR(120.0, middleBpm, 1e-9);
}

// The middle point splits the measure count in half and its BPM matches the
// ramp.
TEST(CalculateMiddlePointTest, RampSplitsMeasureInHalf) {
  double middleTime = 0.0;
  double middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 6.25, 0.0, 10.0, 100.0, 200.0);

  EXPECT_NEAR(3.125, CalculateMeasureAtPosition(100.0, 200.0, 10.0, middleTime),
              1e-6);
  EXPECT_NEAR(CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, middleTime),
              middleBpm, 1e-6);
}

}  // namespace CalculateMiddlePoint_tests

namespace CalculatePositionAtMeasure_tests {

TEST(CalculatePositionAtMeasureTest, ConstantTempoIsMeasureTimes240OverBpm) {
  EXPECT_DOUBLE_EQ(2.0, CalculatePositionAtMeasure(120.0, 120.0, 10.0, 1.0));
}

TEST(CalculatePositionAtMeasureTest, InvertsLinearRamp) {
  EXPECT_NEAR(10.0, CalculatePositionAtMeasure(100.0, 200.0, 10.0, 6.25), 1e-9);
}

TEST(CalculatePositionAtMeasureTest, RoundTripsWithMeasureAtPosition) {
  double measure = CalculateMeasureAtPosition(90.0, 150.0, 8.0, 5.0);
  EXPECT_NEAR(5.0, CalculatePositionAtMeasure(90.0, 150.0, 8.0, measure), 1e-9);
}

}  // namespace CalculatePositionAtMeasure_tests

namespace CalculateSplitMiddlePoints_tests {

TEST(CalculateSplitMiddlePointsTest, EvenSplitAtConstantTempo) {
  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.5, 2.0, 0.0, 2.0,
                             4.0, 120.0, 120.0, 120.0);

  EXPECT_NEAR(1.0, time1, 1e-9);
  EXPECT_NEAR(3.0, time2, 1e-9);
  EXPECT_NEAR(120.0, bpm1, 1e-9);
  EXPECT_NEAR(120.0, bpm2, 1e-9);
}

TEST(CalculateSplitMiddlePointsTest, UnevenSplitAtConstantTempo) {
  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.25, 2.0, 0.0, 2.0,
                             4.0, 120.0, 120.0, 120.0);

  EXPECT_NEAR(1.5, time1, 1e-9);
  EXPECT_NEAR(2.5, time2, 1e-9);
  EXPECT_NEAR(120.0, bpm1, 1e-9);
  EXPECT_NEAR(120.0, bpm2, 1e-9);
}

// The first split point covers (1 - splitRatio) / 2 of the measure on the
// start-to-middle ramp.
TEST(CalculateSplitMiddlePointsTest, FirstPointCoversLeadingMeasureOnRamp) {
  double middleTime = 0.0, middleBpm = 0.0;
  CalculateMiddlePoint(&middleTime, &middleBpm, 6.25, 0.0, 10.0, 100.0, 200.0);

  double time1 = 0.0, time2 = 0.0, bpm1 = 0.0, bpm2 = 0.0;
  CalculateSplitMiddlePoints(&time1, &time2, &bpm1, &bpm2, 0.5, 6.25, 0.0,
                             middleTime, 10.0, 100.0, middleBpm, 200.0);

  EXPECT_NEAR(6.25 * 0.25,
              CalculateMeasureAtPosition(100.0, middleBpm, middleTime, time1),
              1e-6);
  EXPECT_LT(time1, time2);
}

}  // namespace CalculateSplitMiddlePoints_tests

namespace CalculateTempoAtPosition_tests {

TEST(CalculateTempoAtPositionTest, ReturnsStartBpmAtStartTime) {
  EXPECT_DOUBLE_EQ(100.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 0.0));
}

TEST(CalculateTempoAtPositionTest, ReturnsEndBpmAtEndTime) {
  EXPECT_DOUBLE_EQ(200.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 10.0));
}

TEST(CalculateTempoAtPositionTest, InterpolatesLinearlyBetweenPoints) {
  EXPECT_DOUBLE_EQ(150.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 5.0));
  EXPECT_DOUBLE_EQ(175.0,
                   CalculateTempoAtPosition(200.0, 100.0, 0.0, 4.0, 1.0));
}

TEST(CalculateTempoAtPositionTest, HandlesNonZeroStartTime) {
  EXPECT_DOUBLE_EQ(75.0, CalculateTempoAtPosition(60.0, 120.0, 2.0, 6.0, 3.0));
}

TEST(CalculateTempoAtPositionTest, ExtrapolatesBeyondEndTime) {
  EXPECT_DOUBLE_EQ(300.0,
                   CalculateTempoAtPosition(100.0, 200.0, 0.0, 10.0, 20.0));
}

}  // namespace CalculateTempoAtPosition_tests

namespace FindClosestTempoMarker_tests {

using FindClosestTempoMarkerTest = TempoMarkerTest;

TEST_F(FindClosestTempoMarkerTest, ReturnsPreviousMarkerWhenCloser) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindClosestTempoMarker(5.0));
}

TEST_F(FindClosestTempoMarkerTest, ReturnsNextMarkerWhenCloser) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindClosestTempoMarker(7.0));
}

TEST_F(FindClosestTempoMarkerTest, ReturnsFirstMarkerWhenBeforeAll) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(0, FindClosestTempoMarker(1.0));
}

TEST_F(FindClosestTempoMarkerTest, ReturnsLastMarkerWhenAfterAll) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindClosestTempoMarker(10.0));
}

}  // namespace FindClosestTempoMarker_tests

namespace FindNextTempoMarker_tests {

using FindNextTempoMarkerTest = TempoMarkerTest;

TEST_F(FindNextTempoMarkerTest, ReturnsFirstMarkerAfterPosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(2, FindNextTempoMarker(5.0));
}

TEST_F(FindNextTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsAfter) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindNextTempoMarker(5.0));
}

}  // namespace FindNextTempoMarker_tests

namespace FindPreviousTempoMarker_tests {

using FindPreviousTempoMarkerTest = TempoMarkerTest;

TEST_F(FindPreviousTempoMarkerTest, ReturnsLastMarkerBeforePosition) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindPreviousTempoMarker(5.0));
}

TEST_F(FindPreviousTempoMarkerTest, ReturnsNegativeOneWhenNoMarkerIsBefore) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(-1, FindPreviousTempoMarker(1.0));
}

}  // namespace FindPreviousTempoMarker_tests

namespace FindTempoMarker_tests {

using FindTempoMarkerTest = TempoMarkerTest;

TEST_F(FindTempoMarkerTest, ReturnsMarkerWithinRange) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(1, FindTempoMarker(4.5, 1.0));
  EXPECT_EQ(2, FindTempoMarker(7.5, 1.0));
}

TEST_F(FindTempoMarkerTest, ReturnsNegativeOneWhenOutsideRange) {
  timePositions = {0.0, 4.0, 8.0};

  EXPECT_EQ(-1, FindTempoMarker(6.0, 1.0));
}

TEST_F(FindTempoMarkerTest, ReturnsFirstMarkerWhenBeforeAllWithinRange) {
  timePositions = {2.0, 4.0};

  EXPECT_EQ(0, FindTempoMarker(1.5, 1.0));
}

TEST_F(FindTempoMarkerTest, ReturnsNegativeOneWithNoMarkers) {
  EXPECT_EQ(-1, FindTempoMarker(1.0, 1.0));
}

}  // namespace FindTempoMarker_tests

namespace GetProjectSettingsTempo_tests {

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

}  // namespace GetProjectSettingsTempo_tests

namespace InitTempoMap_tests {

using testing::_;

using InitTempoMapTest = TempoMarkerTest;

TEST_F(InitTempoMapTest, InsertsDefaultMarkerWhenMapIsEmpty) {
  EXPECT_CALL(reaper, TimeMap_GetTimeSigAtTime(_, -1.0, _, _, _))
      .WillOnce([](ReaProject*, double, int* num, int* denom, double*) {
        if (num) *num = 4;
        if (denom) *denom = 4;
      });
  EXPECT_CALL(reaper, GetProjectTimeSignature2(_, _, _))
      .WillOnce([](ReaProject*, double* bpm, double*) { *bpm = 120.0; });
  EXPECT_CALL(reaper,
              SetTempoTimeSigMarker(_, -1, 0.0, -1, -1, 120.0, 0, 0, false))
      .WillOnce(testing::Return(true));

  InitTempoMap();
}

TEST_F(InitTempoMapTest, LeavesExistingMapUntouched) {
  timePositions = {0.0, 8.0};
  EXPECT_CALL(reaper, SetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
      .Times(0);

  InitTempoMap();
}

}  // namespace InitTempoMap_tests

namespace RemoveTempoMap_tests {

using testing::_;

using RemoveTempoMapTest = TempoMarkerTest;

// Chunk of the tempo envelope as REAPER reports it, with two points.
const char kTempoEnvChunk[] =
    "<TEMPOENVEX\n"
    "ACT 1 0\n"
    "VIS 1 0 1\n"
    "LANEHEIGHT 0 0\n"
    "ARM 0\n"
    "DEFSHAPE 0 -1 -1\n"
    "PT 0 120 0\n"
    "PT 8 140 0\n"
    ">\n";

TEST_F(RemoveTempoMapTest, DeletesAllPointsAndHidesEnvelope) {
  timePositions = {0.0, 8.0};
  bpms = {120.0, 140.0};

  TrackEnvelope* tempoEnv = reinterpret_cast<TrackEnvelope*>(0x1);
  ON_CALL(reaper, CSurf_TrackFromID(_, _))
      .WillByDefault(testing::Return(reinterpret_cast<MediaTrack*>(0x2)));
  ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
      .WillByDefault(testing::Return(tempoEnv));
  ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) {
    std::free(ptr);
  });

  std::string committed;
  EXPECT_CALL(reaper, GetSetObjectState(tempoEnv, _))
      .WillRepeatedly([&committed](void*, const char* str) -> char* {
        if (str[0] == '\0') return strdup(kTempoEnvChunk);
        committed = str;
        return nullptr;
      });
  EXPECT_CALL(reaper, UpdateTimeline()).Times(testing::AtLeast(1));

  RemoveTempoMap();

  EXPECT_EQ(std::string::npos, committed.find("PT "));
  EXPECT_NE(std::string::npos, committed.find("VIS 0 "));
}

}  // namespace RemoveTempoMap_tests

namespace UnselectAllTempoMarkers_tests {

using testing::_;

using UnselectAllTempoMarkersTest = TempoMarkerTest;

TEST_F(UnselectAllTempoMarkersTest, DeselectsEveryTempoPoint) {
  TrackEnvelope* tempoEnv = reinterpret_cast<TrackEnvelope*>(0x1);
  ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
      .WillByDefault(testing::Return(tempoEnv));
  EXPECT_CALL(reaper, CountEnvelopePoints(tempoEnv))
      .WillRepeatedly(testing::Return(3));

  std::vector<int> selectedIdx;
  EXPECT_CALL(reaper, SetEnvelopePoint(tempoEnv, _, nullptr, nullptr, nullptr,
                                       nullptr, _, _))
      .WillRepeatedly([&selectedIdx](TrackEnvelope*, int idx, double*, double*,
                                     int*, double*, bool* sel, bool*) {
        EXPECT_FALSE(*sel);
        selectedIdx.push_back(idx);
        return true;
      });

  UnselectAllTempoMarkers();

  EXPECT_EQ((std::vector<int>{0, 1, 2}), selectedIdx);
}

TEST_F(UnselectAllTempoMarkersTest, DoesNothingWithoutTempoPoints) {
  TrackEnvelope* tempoEnv = reinterpret_cast<TrackEnvelope*>(0x1);
  ON_CALL(reaper, GetTrackEnvelopeByName(_, _))
      .WillByDefault(testing::Return(tempoEnv));
  EXPECT_CALL(reaper, CountEnvelopePoints(tempoEnv))
      .WillOnce(testing::Return(0));
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);

  UnselectAllTempoMarkers();
}

}  // namespace UnselectAllTempoMarkers_tests

namespace UpdateTempoTimeline_tests {

using testing::_;

using UpdateTempoTimelineTest = TempoMarkerTest;

TEST_F(UpdateTempoTimelineTest, RewritesFirstMarkerAndRefreshesTimeline) {
  EXPECT_CALL(reaper, GetTempoTimeSigMarker(_, 0, _, _, _, _, _, _, _))
      .WillOnce([](ReaProject*, int, double* timepos, int*, double*,
                   double* bpm, int* num, int* denom, bool* linear) {
        *timepos = 4.0;
        *bpm = 150.0;
        *num = 6;
        *denom = 8;
        *linear = true;
        return true;
      });
  EXPECT_CALL(reaper, SetTempoTimeSigMarker(nullptr, 0, 4.0, -1, -1.0, 150.0, 6,
                                            8, true))
      .WillOnce(testing::Return(true));
  EXPECT_CALL(reaper, UpdateTimeline()).Times(1);

  UpdateTempoTimeline();
}

}  // namespace UpdateTempoTimeline_tests

namespace ConstructReceiveEnv_tests {

using testing::HasSubstr;

using ConstructReceiveEnvTest = MiscEnvelopeTest;

TEST_F(ConstructReceiveEnvTest, ReturnsEmptyForUnsupportedType) {
  EXPECT_EQ(0, ConstructReceiveEnv(PITCH, 0.5, false).GetLength());
}

TEST_F(ConstructReceiveEnvTest, BuildsAuxVolumeEnvelopeWithDefaults) {
  EXPECT_STREQ(
      "<AUXVOLENV\n"
      "ACT 1\n"
      "VIS 1 0 1\n"
      "LANEHEIGHT 0 0\n"
      "ARM 1\n"
      "DEFSHAPE 0 -1 -1\n"
      "PT 0.00000000 0.50000000 0\n"
      ">\n",
      ConstructReceiveEnv(VOLUME, 0.5, false).Get());
}

TEST_F(ConstructReceiveEnvTest, BuildsHardwarePanEnvelopeFromConfig) {
  SetConfigVar(configVars, "defenvs", FAST_START << 16);
  SetConfigVar(configVars, "defautomode", 1 << 9);
  SetConfigVar(configVars, "envlanes", 1);
  SetConfigVar(configVars, "volenvrange", 2);

  EXPECT_STREQ(
      "<HWPANENV\n"
      "ACT 1\n"
      "VIS 1 1 1\n"
      "LANEHEIGHT 0 0\n"
      "ARM 0\n"
      "DEFSHAPE 3 -1 -1\n"
      "VOLTYPE 1\n"
      "PT 0.00000000 0.25000000 3\n"
      ">\n",
      ConstructReceiveEnv(PAN, 0.25, true).Get());
}

TEST_F(ConstructReceiveEnvTest, MuteUsesSquareShapeRegardlessOfDefault) {
  SetConfigVar(configVars, "defenvs", FAST_START << 16);

  WDL_FastString env = ConstructReceiveEnv(MUTE, 1.0, false);
  EXPECT_THAT(env.Get(), HasSubstr("<AUXMUTEENV\n"));
  EXPECT_THAT(env.Get(), HasSubstr("DEFSHAPE 1 -1 -1\n"));
  EXPECT_THAT(env.Get(), HasSubstr("PT 0.00000000 1.00000000 1\n"));
}

}  // namespace ConstructReceiveEnv_tests

namespace CountTrackEnvelopePanels_tests {

using testing::Return;
using testing::StrEq;

MediaTrack* const kPanelTrack = reinterpret_cast<MediaTrack*>(0x10);

class CountTrackEnvelopePanelsTest : public MiscEnvelopeTest {
 protected:
  void SetUp() override {
    MiscEnvelopeTest::SetUp();

    // Track header (without envelopes) is 50px high, with envelopes 150px
    ON_CALL(reaper, GetMediaTrackInfo_Value(kPanelTrack, StrEq("I_TCPH")))
        .WillByDefault(Return(50));
    ON_CALL(reaper, GetMediaTrackInfo_Value(kPanelTrack, StrEq("I_WNDH")))
        .WillByDefault(Return(150));
  }

  void AddEnvelope(int index, double tcpY, double tcpH) {
    TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x100 + index);
    ON_CALL(reaper, GetTrackEnvelope(kPanelTrack, index))
        .WillByDefault(Return(env));
    ON_CALL(reaper, GetEnvelopeInfo_Value(env, StrEq("I_TCPY")))
        .WillByDefault(Return(tcpY));
    ON_CALL(reaper, GetEnvelopeInfo_Value(env, StrEq("I_TCPH")))
        .WillByDefault(Return(tcpH));
  }
};

// Only visible envelopes below the track header are panels
TEST_F(CountTrackEnvelopePanelsTest, CountsVisibleEnvelopesBelowHeader) {
  ON_CALL(reaper, CountTrackEnvelopes(kPanelTrack)).WillByDefault(Return(4));
  AddEnvelope(0, 50, 40);   // visible panel
  AddEnvelope(1, 90, 0);    // hidden
  AddEnvelope(2, 10, 40);   // above the track header
  AddEnvelope(3, 120, 30);  // visible panel

  EXPECT_EQ(2, CountTrackEnvelopePanels(kPanelTrack));
}

TEST_F(CountTrackEnvelopePanelsTest, ReturnsZeroWhenNoEnvelopesAreShown) {
  ON_CALL(reaper, GetMediaTrackInfo_Value(kPanelTrack, StrEq("I_WNDH")))
      .WillByDefault(Return(50));
  ON_CALL(reaper, CountTrackEnvelopes(kPanelTrack)).WillByDefault(Return(1));
  AddEnvelope(0, 50, 40);

  EXPECT_EQ(0, CountTrackEnvelopePanels(kPanelTrack));
}

}  // namespace CountTrackEnvelopePanels_tests

namespace EnvVis_tests {

using EnvVisTest = MiscEnvelopeTest;

TEST_F(EnvVisTest, ReportsVisibleInLane) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "ACT 1\nVIS 1 1 1\nLANEHEIGHT 0 0\n";

  bool lane = false;
  EXPECT_TRUE(EnvVis(env, &lane));
  EXPECT_TRUE(lane);
}

TEST_F(EnvVisTest, ReportsVisibleOutsideLane) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "VIS 1 0 1\n";

  bool lane = true;
  EXPECT_TRUE(EnvVis(env, &lane));
  EXPECT_FALSE(lane);
}

TEST_F(EnvVisTest, ReportsHiddenEnvelope) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "VIS 0 1 1\n";

  bool lane = false;
  EXPECT_FALSE(EnvVis(env, &lane));
  EXPECT_TRUE(lane);
}

TEST_F(EnvVisTest, ReportsHiddenWithoutVisLine) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "ACT 1\n";

  bool lane = true;
  EXPECT_FALSE(EnvVis(env, &lane));
  EXPECT_FALSE(lane);
}

}  // namespace EnvVis_tests

namespace GetDefaultPointShape_tests {

using GetDefaultPointShapeTest = MiscEnvelopeTest;

// The default shape is stored in the upper 16 bits of the "defenvs" config var
TEST_F(GetDefaultPointShapeTest, DefaultsToLinearWithoutConfigVar) {
  EXPECT_EQ(LINEAR, GetDefaultPointShape());
}

TEST_F(GetDefaultPointShapeTest, IgnoresLowerBits) {
  SetConfigVar(configVars, "defenvs", (FAST_END << 16) | 0xFFFF);

  EXPECT_EQ(FAST_END, GetDefaultPointShape());
}

}  // namespace GetDefaultPointShape_tests

namespace GetEffectiveAutomationMode_tests {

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

}  // namespace GetEffectiveAutomationMode_tests

namespace GetEnvId_tests {

using GetEnvIdTest = TrackLayoutTest;

TEST_F(GetEnvIdTest, ReturnsIndexWithinGivenParent) {
  EXPECT_EQ(1, GetEnvId(kTrack1EnvB, kTrack1));
}

TEST_F(GetEnvIdTest, ReturnsMinusOneWhenNotInGivenParent) {
  EXPECT_EQ(-1, GetEnvId(kTrack1EnvB, kTrack0));
}

TEST_F(GetEnvIdTest, ResolvesParentWhenNotGiven) {
  EXPECT_EQ(1, GetEnvId(kTrack1EnvB));
}

}  // namespace GetEnvId_tests

namespace GetEnvParent_tests {

using GetEnvParentTest = TrackLayoutTest;

TEST_F(GetEnvParentTest, FindsTrackOwningEnvelope) {
  EXPECT_EQ(kTrack1, GetEnvParent(kTrack1EnvB));
}

TEST_F(GetEnvParentTest, FindsMasterTrackEnvelope) {
  EXPECT_EQ(kMaster, GetEnvParent(kMasterEnv));
}

TEST_F(GetEnvParentTest, ReturnsNullForUnknownEnvelope) {
  EXPECT_EQ(nullptr, GetEnvParent(reinterpret_cast<TrackEnvelope*>(0x999)));
}

}  // namespace GetEnvParent_tests

namespace GetEnvType_tests {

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

}  // namespace GetEnvType_tests

namespace GetSelPoints_tests {

using testing::ElementsAre;
using testing::IsEmpty;

using GetSelPointsTest = MiscEnvelopeTest;

// Point flags are the 6th token of a PT line, bit 0 is the selected flag
TEST_F(GetSelPointsTest, ReturnsIdsOfSelectedPoints) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] =
      "ACT 1\n"
      "PT 0.0 0.5 0 0 1\n"
      "PT 1.0 0.25 0 0 0\n"
      "PT 2.0 0.1 0 0 3\n";

  EXPECT_THAT(GetSelPoints(env), ElementsAre(0, 2));
}

TEST_F(GetSelPointsTest, ReturnsEmptyWithoutPoints) {
  TrackEnvelope* env = reinterpret_cast<TrackEnvelope*>(0x10);
  chunks[env] = "ACT 1\nVIS 1 0 1\n";

  EXPECT_THAT(GetSelPoints(env), IsEmpty());
}

}  // namespace GetSelPoints_tests

namespace GetSendEnvEffectiveAutomationMode_tests {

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

}  // namespace GetSendEnvEffectiveAutomationMode_tests

namespace GetTakeEnvParent_tests {

using testing::_;
using testing::Return;
using testing::StrEq;

MediaItem* const kItem1 = reinterpret_cast<MediaItem*>(0x100);
MediaItem* const kItem2 = reinterpret_cast<MediaItem*>(0x101);
MediaItem_Take* const kTake1 = reinterpret_cast<MediaItem_Take*>(0x200);
MediaItem_Take* const kTake2 = reinterpret_cast<MediaItem_Take*>(0x201);

using GetTakeEnvParentTest = MiscEnvelopeTest;

class GetTakeEnvParentProjectTest : public GetTakeEnvParentTest {
 protected:
  void SetUp() override {
    GetTakeEnvParentTest::SetUp();

    ON_CALL(reaper, CountMediaItems(_)).WillByDefault(Return(2));
    ON_CALL(reaper, GetMediaItem(_, 0)).WillByDefault(Return(kItem1));
    ON_CALL(reaper, GetMediaItem(_, 1)).WillByDefault(Return(kItem2));
    ON_CALL(reaper, CountTakes(_)).WillByDefault(Return(1));
    ON_CALL(reaper, GetTake(kItem1, 0)).WillByDefault(Return(kTake1));
    ON_CALL(reaper, GetTake(kItem2, 0)).WillByDefault(Return(kTake2));
  }
};

TEST_F(GetTakeEnvParentProjectTest, FindsTakeOwningPanEnvelope) {
  TrackEnvelope* pan = reinterpret_cast<TrackEnvelope*>(0x300);
  ON_CALL(reaper, GetTakeEnvelopeByName(kTake2, StrEq("Pan")))
      .WillByDefault(Return(pan));

  BR_EnvType type = UNKNOWN;
  EXPECT_EQ(kTake2, GetTakeEnvParent(pan, &type));
  EXPECT_EQ(PAN, type);
}

TEST_F(GetTakeEnvParentProjectTest, ReportsParameterEnvelopeOnTake) {
  TrackEnvelope* fx = reinterpret_cast<TrackEnvelope*>(0x301);
  ON_CALL(reaper, CountTakeEnvelopes(kTake1)).WillByDefault(Return(1));
  ON_CALL(reaper, GetTakeEnvelope(kTake1, 0)).WillByDefault(Return(fx));

  BR_EnvType type = UNKNOWN;
  EXPECT_EQ(kTake1, GetTakeEnvParent(fx, &type));
  EXPECT_EQ(PARAMETER, type);
}

TEST_F(GetTakeEnvParentProjectTest, ReturnsNullForEnvelopeOfNoTake) {
  TrackEnvelope* orphan = reinterpret_cast<TrackEnvelope*>(0x302);

  BR_EnvType type = PLAYRATE;
  EXPECT_EQ(nullptr, GetTakeEnvParent(orphan, &type));
  EXPECT_EQ(UNKNOWN, type);
}

TEST_F(GetTakeEnvParentTest, ReturnsNullForNullEnvelope) {
  EXPECT_CALL(reaper, CountMediaItems(_)).Times(0);

  BR_EnvType type = PLAYRATE;
  EXPECT_EQ(nullptr, GetTakeEnvParent(nullptr, &type));
  EXPECT_EQ(UNKNOWN, type);
}

}  // namespace GetTakeEnvParent_tests

namespace GetTakeEnv_tests {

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

}  // namespace GetTakeEnv_tests

namespace GetTempoEnv_tests {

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

}  // namespace GetTempoEnv_tests

namespace GetVolEnvPreFX_tests {

using testing::Return;
using testing::StrEq;

using GetVolEnvPreFXTest = MiscEnvelopeTest;

TEST_F(GetVolEnvPreFXTest, LooksUpPreFXVolumeEnvelopeByName) {
  MediaTrack* track = reinterpret_cast<MediaTrack*>(0x10);
  TrackEnvelope* volumePreFX = reinterpret_cast<TrackEnvelope*>(0x20);
  EXPECT_CALL(reaper, GetTrackEnvelopeByName(track, StrEq("Volume (Pre-FX)")))
      .WillOnce(Return(volumePreFX));

  EXPECT_EQ(volumePreFX, GetVolEnvPreFX(track));
}

}  // namespace GetVolEnvPreFX_tests

namespace GetVolEnv_tests {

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

}  // namespace GetVolEnv_tests

namespace ShowSendEnvelopes_tests {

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

}  // namespace ShowSendEnvelopes_tests

namespace ToggleShowSendEnvelope_tests {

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

}  // namespace ToggleShowSendEnvelope_tests

namespace BrEnvelope_tests {

// Same fake point store as the commit tests: unselected points at times
// 0, 1, 2 with values 0.1, 0.2, 0.3.
using BrEnvelopeTest = EnvelopeCommit_tests::BrEnvelopeCommitTest;
using EnvelopeCommit_tests::kEnvelope;

TEST_F(BrEnvelopeTest, DefaultConstructedEnvelopeIsEmpty) {
  BR_Envelope envelope;
  EXPECT_EQ(0, envelope.CountPoints());
  EXPECT_EQ(nullptr, envelope.GetPointer());
  EXPECT_FALSE(envelope.ValidateId(0));
}

TEST_F(BrEnvelopeTest, ConstructorReadsPointsFromEnvelope) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_EQ(3, envelope.CountPoints());
  EXPECT_EQ(kEnvelope, envelope.GetPointer());

  double position, value;
  ASSERT_TRUE(envelope.GetPoint(1, &position, &value, nullptr, nullptr));
  EXPECT_DOUBLE_EQ(1.0, position);
  EXPECT_DOUBLE_EQ(0.2, value);
}

TEST_F(BrEnvelopeTest, GetPointZeroesOutputsForInvalidId) {
  BR_Envelope envelope(kEnvelope);
  double position = 9, value = 9, bezier = 9;
  int shape = 9;
  EXPECT_FALSE(envelope.GetPoint(3, &position, &value, &shape, &bezier));
  EXPECT_DOUBLE_EQ(0.0, position);
  EXPECT_DOUBLE_EQ(0.0, value);
  EXPECT_EQ(0, shape);
  EXPECT_DOUBLE_EQ(0.0, bezier);
}

TEST_F(BrEnvelopeTest, SetPointUpdatesOnlyProvidedFields) {
  BR_Envelope envelope(kEnvelope);
  double newValue = 0.7;
  ASSERT_TRUE(envelope.SetPoint(0, nullptr, &newValue, nullptr, nullptr));

  double position, value;
  envelope.GetPoint(0, &position, &value, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(0.0, position);
  EXPECT_DOUBLE_EQ(0.7, value);
  EXPECT_FALSE(envelope.SetPoint(3, nullptr, &newValue, nullptr, nullptr));
}

TEST_F(BrEnvelopeTest, CreatePointInsertsAtRequestedIndex) {
  BR_Envelope envelope(kEnvelope);
  ASSERT_TRUE(envelope.CreatePoint(1, 0.5, 0.9, 0, 0.0, true));
  EXPECT_EQ(4, envelope.CountPoints());
  EXPECT_TRUE(envelope.GetSelection(1));

  double position, value;
  envelope.GetPoint(1, &position, &value, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(0.5, position);
  EXPECT_DOUBLE_EQ(0.9, value);

  envelope.GetPoint(2, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(1.0, position);
}

TEST_F(BrEnvelopeTest, CreatePointAppendsWhenIdIsPastTheEnd) {
  BR_Envelope envelope(kEnvelope);
  ASSERT_TRUE(envelope.CreatePoint(10, 5.0, 0.4, 0, 0.0, false));
  EXPECT_EQ(4, envelope.CountPoints());

  double position;
  envelope.GetPoint(3, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(5.0, position);
}

TEST_F(BrEnvelopeTest, CreatePointRejectsNegativeId) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_FALSE(envelope.CreatePoint(-1, 0.5, 0.9, 0, 0.0, false));
  EXPECT_EQ(3, envelope.CountPoints());
}

TEST_F(BrEnvelopeTest, SetCreatePointWithMinusOneAppendsPoint) {
  BR_Envelope envelope(kEnvelope);
  ASSERT_TRUE(envelope.SetCreatePoint(-1, 4.0, 0.5, 0, 0.0, false));
  EXPECT_EQ(4, envelope.CountPoints());

  double position;
  envelope.GetPoint(3, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(4.0, position);
}

TEST_F(BrEnvelopeTest, DeletePointRemovesOnlyThatPoint) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_TRUE(envelope.DeletePoint(1));
  EXPECT_EQ(2, envelope.CountPoints());

  double position;
  envelope.GetPoint(1, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(2.0, position);
  EXPECT_FALSE(envelope.DeletePoint(2));
}

TEST_F(BrEnvelopeTest, DeletePointsRemovesInclusiveRangeInAnyOrder) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_EQ(2, envelope.DeletePoints(1, 0));
  EXPECT_EQ(1, envelope.CountPoints());
}

TEST_F(BrEnvelopeTest, DeletePointsInRangeRemovesPointsWithinBounds) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_EQ(2, envelope.DeletePointsInRange(0.5, 2.0));
  ASSERT_EQ(1, envelope.CountPoints());

  double position;
  envelope.GetPoint(0, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(0.0, position);
}

TEST_F(BrEnvelopeTest, DeleteAllPointsEmptiesEnvelope) {
  BR_Envelope envelope(kEnvelope);
  envelope.DeleteAllPoints();
  EXPECT_EQ(0, envelope.CountPoints());
  EXPECT_FALSE(envelope.ValidateId(0));
}

TEST_F(BrEnvelopeTest, SortOrdersPointsByPositionAfterMove) {
  BR_Envelope envelope(kEnvelope);
  double newPosition = 2.5;
  ASSERT_TRUE(envelope.SetPoint(0, &newPosition, nullptr, nullptr, nullptr));
  envelope.Sort();

  double position;
  envelope.GetPoint(0, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(1.0, position);
  envelope.GetPoint(2, &position, nullptr, nullptr, nullptr);
  EXPECT_DOUBLE_EQ(2.5, position);
}

TEST_F(BrEnvelopeTest, SetSelectionTogglesPointSelection) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_FALSE(envelope.GetSelection(1));
  EXPECT_TRUE(envelope.SetSelection(1, true));
  EXPECT_TRUE(envelope.GetSelection(1));
  EXPECT_FALSE(envelope.SetSelection(5, true));
  EXPECT_FALSE(envelope.GetSelection(5));
}

TEST_F(BrEnvelopeTest, UpdateSelectedTracksSelectedIndices) {
  BR_Envelope envelope(kEnvelope);
  envelope.SetSelection(0, true);
  envelope.SetSelection(2, true);
  envelope.UpdateSelected();

  ASSERT_EQ(2, envelope.CountSelected());
  EXPECT_EQ(0, envelope.GetSelected(0));
  EXPECT_EQ(2, envelope.GetSelected(1));
}

TEST_F(BrEnvelopeTest, UnselectAllClearsEverySelection) {
  BR_Envelope envelope(kEnvelope);
  envelope.SetSelection(0, true);
  envelope.SetSelection(2, true);
  envelope.UnselectAll();

  EXPECT_FALSE(envelope.GetSelection(0));
  EXPECT_FALSE(envelope.GetSelection(2));
}

TEST_F(BrEnvelopeTest, ConsequentialSelectionsAreGroupedIntoRuns) {
  BR_Envelope envelope(kEnvelope);
  ASSERT_TRUE(envelope.CreatePoint(3, 3.0, 0.4, 0, 0.0, false));
  envelope.SetSelection(0, true);
  envelope.SetSelection(1, true);
  envelope.SetSelection(3, true);
  envelope.UpdateSelected();

  ASSERT_EQ(2, envelope.CountConseq());
  int start, end;
  ASSERT_TRUE(envelope.GetConseq(0, &start, &end));
  EXPECT_EQ(0, start);
  EXPECT_EQ(1, end);
  ASSERT_TRUE(envelope.GetConseq(1, &start, &end));
  EXPECT_EQ(3, start);
  EXPECT_EQ(3, end);
  EXPECT_FALSE(envelope.GetConseq(2, &start, &end));
}

TEST_F(BrEnvelopeTest, GetSelectedPointsExtremaSpansSelectedValues) {
  BR_Envelope envelope(kEnvelope);
  envelope.SetSelection(0, true);
  envelope.SetSelection(2, true);

  double minimum, maximum;
  envelope.GetSelectedPointsExtrema(&minimum, &maximum);
  EXPECT_DOUBLE_EQ(0.1, minimum);
  EXPECT_DOUBLE_EQ(0.3, maximum);
}

TEST_F(BrEnvelopeTest, FindPreviousAndNextUseStrictPositionComparison) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_EQ(0, envelope.FindPrevious(0.5));
  EXPECT_EQ(1, envelope.FindNext(0.5));
  EXPECT_EQ(-1, envelope.FindPrevious(0.0));
  EXPECT_FALSE(envelope.ValidateId(envelope.FindNext(2.0)));
}

TEST_F(BrEnvelopeTest, FindClosestPicksNearestNeighbour) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_EQ(1, envelope.FindClosest(1.3));
  EXPECT_EQ(2, envelope.FindClosest(1.8));
  EXPECT_EQ(0, envelope.FindClosest(-5.0));
  EXPECT_EQ(2, envelope.FindClosest(10.0));
}

TEST_F(BrEnvelopeTest, FindReturnsPointWithinSurroundingRange) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_EQ(1, envelope.Find(1.05, 0.1));
  EXPECT_EQ(-1, envelope.Find(1.5, 0.1));
  EXPECT_EQ(-1, envelope.Find(0.5));
}

TEST_F(BrEnvelopeTest, ValueAtPositionInterpolatesBetweenPoints) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_NEAR(0.15, envelope.ValueAtPosition(0.5, true), 1e-9);
}

TEST_F(BrEnvelopeTest, ValueAtPositionClampsOutsidePointRange) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_DOUBLE_EQ(0.1, envelope.ValueAtPosition(-1.0, true));
  EXPECT_DOUBLE_EQ(0.3, envelope.ValueAtPosition(10.0, true));
}

TEST_F(BrEnvelopeTest, SnapValueLeavesValueUnchangedForNonPitchEnvelope) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_DOUBLE_EQ(0.123, envelope.SnapValue(0.123));
}

TEST_F(BrEnvelopeTest, NormalizedDisplayValueRoundTripsThroughRealValue) {
  BR_Envelope envelope(kEnvelope);
  const double normalized = envelope.NormalizedDisplayValue(0.2);
  EXPECT_NEAR(0.2, envelope.RealValue(normalized), 1e-9);
}

TEST_F(BrEnvelopeTest, PropertySettersAreReportedBack) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_TRUE(envelope.IsVisible());
  envelope.SetVisible(false);
  EXPECT_FALSE(envelope.IsVisible());

  envelope.SetActive(true);
  EXPECT_TRUE(envelope.IsActive());

  envelope.SetArmed(true);
  EXPECT_TRUE(envelope.IsArmed());

  envelope.SetInLane(true);
  EXPECT_TRUE(envelope.IsInLane());

  envelope.SetLaneHeight(120);
  EXPECT_EQ(120, envelope.GetLaneHeight());

  envelope.SetDefaultShape(2);
  EXPECT_EQ(2, envelope.GetDefaultShape());

  envelope.SetAIoptions(3);
  EXPECT_EQ(3, envelope.GetAIoptions());
}

TEST_F(BrEnvelopeTest, TrackEnvelopeIsNotTempoOrTake) {
  BR_Envelope envelope(kEnvelope);
  EXPECT_FALSE(envelope.IsTempo());
  EXPECT_FALSE(envelope.IsTakeEnvelope());
  EXPECT_EQ(nullptr, envelope.GetTake());
}

TEST_F(BrEnvelopeTest, DataPointerRoundTrips) {
  BR_Envelope envelope(kEnvelope);
  int marker = 0;
  envelope.SetData(&marker);
  EXPECT_EQ(&marker, envelope.GetData());
}

TEST_F(BrEnvelopeTest, TimeSignatureAccessorsRejectNonTempoEnvelopes) {
  BR_Envelope envelope(kEnvelope);
  bool sig = true, partial = true;
  int num = 9, den = 9;
  EXPECT_FALSE(envelope.GetTimeSig(0, &sig, &partial, &num, &den));
  EXPECT_FALSE(envelope.SetTimeSig(0, true, false, 4, 4));
}

TEST_F(BrEnvelopeTest, CopyConstructedEnvelopeMatchesOriginal) {
  BR_Envelope original(kEnvelope);
  BR_Envelope copy(original);

  EXPECT_TRUE(copy == original);
  EXPECT_FALSE(copy != original);
  EXPECT_EQ(3, copy.CountPoints());
  EXPECT_EQ(kEnvelope, copy.GetPointer());
}

TEST_F(BrEnvelopeTest, AssignmentCopiesPointsAndComparisonDetectsEdits) {
  BR_Envelope original(kEnvelope);
  BR_Envelope assigned;
  assigned = original;
  EXPECT_TRUE(assigned == original);

  double newValue = 0.7;
  original.SetPoint(0, nullptr, &newValue, nullptr, nullptr);
  EXPECT_TRUE(assigned != original);
  EXPECT_FALSE(assigned == original);
}

}  // namespace BrEnvelope_tests
