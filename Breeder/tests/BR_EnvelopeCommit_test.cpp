// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "Breeder/BR_EnvelopeUtil.h"
#include "ReaperApiMock.h"
#include "SwsStubs.h"

using testing::_;
using testing::DoubleEq;
using testing::InSequence;
using testing::Mock;
using testing::NiceMock;
using testing::Pointee;
using testing::Truly;

namespace {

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
    configVars["envclicksegmode"] = 0;
    configVars["pooledenvs"] = 0;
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

  void TearDown() override {
    SetEnvelopesLocked(false);
    ReaperApiMock::Uninstall();
  }

  // Chunk returned when the envelope state is read, mirroring the properties
  // REAPER reports
  std::string ReadChunk() const {
    return std::string("<VOLENV\n") + "ACT 0 -1\n" + "VIS 1 0 1\n" +
           "LANEHEIGHT 0 0\n" + "ARM 0\n" + "DEFSHAPE 0 -1 -1\n" +
           "PT 0 0.1 0 0 0 0 0\n" + ">";
  }

  NiceMock<ReaperApiMock> reaper;
  std::vector<FakePoint> points;
  std::map<std::string, int> configVars;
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

  SetEnvelopesLocked(true);
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);
  EXPECT_CALL(reaper, UpdateArrange()).Times(0);
  EXPECT_FALSE(envelope.Commit());
  Mock::VerifyAndClearExpectations(&reaper);

  SetEnvelopesLocked(false);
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
  configVars["envclicksegmode"] = 0x41;  // bits 0 and 6
  configVars["pooledenvs"] = 0xF;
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

}  // namespace
