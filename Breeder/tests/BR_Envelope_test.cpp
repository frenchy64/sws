// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Envelope.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include "ReaperApiMock.h"
#include "SharedStubs.h"

namespace {

using testing::_;
using testing::DoubleNear;
using testing::NiceMock;
using testing::Return;
using testing::StrEq;

TrackEnvelope* const kEnv = reinterpret_cast<TrackEnvelope*>(0x300);
MediaTrack* const kTrack = reinterpret_cast<MediaTrack*>(0x301);
ReaProject* const kProject = reinterpret_cast<ReaProject*>(0x302);

struct FakePoint {
  double time;
  double value;
  bool selected;
};

// Builds a command the way REAPER passes one to an action: `user` carries the
// direction/mode the action was registered with.
COMMAND_T MakeCommand(int user) {
  COMMAND_T ct{};
  ct.user = user;
  ct.accel.desc = "SWS/BR: test envelope action";
  return ct;
}

// Fixture for the commands in BR_Envelope.h. The selected envelope is `kEnv`
// and its points live in `points`. The state chunk reports the same points so
// code that parses chunks (CursorToEnv1, BR_Envelope's properties) agrees with
// the point API.
class BrEnvelopeCommandTest : public testing::Test {
 protected:
  void SetUp() override {
    points = {{0.0, 0.5, false},
              {1.0, 0.5, false},
              {2.0, 0.5, false},
              {3.0, 0.5, false}};
    selectedEnv = kEnv;
    cursor = 0.0;
    loopStart = loopEnd = 0.0;
    arrangeStart = 0.0;
    arrangeEnd = 10.0;

    for (const char* name :
         {"projsellock", "envclicksegmode", "undomask", "pooledenvs",
          "tempoenvtimelock", "envtrimadjmode"})
      configVars[name] = 0;

    ON_CALL(reaper, GetSelectedEnvelope(_)).WillByDefault([this](ReaProject*) {
      return selectedEnv;
    });
    ON_CALL(reaper, GetSelectedTrackEnvelope(_))
        .WillByDefault([this](ReaProject*) { return selectedEnv; });
    ON_CALL(reaper, GetCursorPositionEx(_)).WillByDefault([this](ReaProject*) {
      return cursor;
    });
    ON_CALL(reaper, CSurf_TrackFromID(_, _)).WillByDefault(Return(kTrack));
    // Per-project state (such as saved envelope selections) is keyed by the
    // current project, so the project must be a stable, non-null handle.
    ON_CALL(reaper, GetCurrentProjectInLoadSave())
        .WillByDefault(Return(kProject));
    ON_CALL(reaper, EnumProjects(_, _, _)).WillByDefault(Return(kProject));
    // Track selection state: nothing is selected, so the master track is not
    // either (I_SELECTED reads as 0).
    ON_CALL(reaper, GetSetMediaTrackInfo(_, _, _))
        .WillByDefault(Return(static_cast<void*>(&noneSelected)));
    // Envelope evaluation is only needed for the value of newly created points;
    // a flat envelope at 0.5 is enough for these tests.
    // Fader/scaling conversions are identity for the default (linear) mode
    ON_CALL(reaper, ScaleFromEnvelopeMode(_, _))
        .WillByDefault([](int, double v) { return v; });
    ON_CALL(reaper, ScaleToEnvelopeMode(_, _)).WillByDefault([](int, double v) {
      return v;
    });
    ON_CALL(reaper, Envelope_Evaluate(_, _, _, _, _, _, _, _))
        .WillByDefault([](TrackEnvelope*, double, double, int, double* value,
                          double*, double*, double*) {
          if (value) *value = 0.5;
          return 1;
        });

    ON_CALL(reaper, GetSet_LoopTimeRange2(_, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, bool isSet, bool, double* start,
                              double* end, bool) {
          if (!isSet) {
            *start = loopStart;
            *end = loopEnd;
          } else {
            loopStart = *start;
            loopEnd = *end;
          }
        });
    ON_CALL(reaper, GetSet_ArrangeView2(_, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, bool isSet, int, int, double* start,
                              double* end) {
          if (!isSet) {
            *start = arrangeStart;
            *end = arrangeEnd;
          }
        });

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
          if (shape) *shape = 0;
          if (bezier) *bezier = 0;
          if (selected) *selected = p.selected;
          return true;
        });

    ON_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _))
        .WillByDefault([this](TrackEnvelope*, int idx, double* time,
                              double* value, int*, double*, bool* selected,
                              bool*) {
          if (idx < 0 || idx >= static_cast<int>(points.size())) return false;
          FakePoint& p = points[idx];
          if (time) p.time = *time;
          if (value) p.value = *value;
          if (selected) p.selected = *selected;
          return true;
        });

    ON_CALL(reaper, InsertEnvelopePoint(_, _, _, _, _, _, _))
        .WillByDefault([this](TrackEnvelope*, double time, double value, int,
                              double, bool selected, bool*) {
          points.push_back({time, value, selected});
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
          if (chunk && *chunk != '\0') return nullptr;  // writes are ignored
          std::string state = ChunkText();
          char* copy = static_cast<char*>(std::malloc(state.size() + 1));
          std::memcpy(copy, state.c_str(), state.size() + 1);
          return copy;
        });

    ON_CALL(reaper, FreeHeapPtr(_)).WillByDefault([](void* ptr) {
      std::free(ptr);
    });

    ON_CALL(reaper, get_config_var(_, _))
        .WillByDefault([this](const char* name, int* size) -> void* {
          if (size) *size = sizeof(int);
          return &configVars[name];
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override { ReaperApiMock::Uninstall(); }

  std::string ChunkText() const {
    std::string state =
        "<VOLENV\nACT 0 -1\nVIS 1 0 1\nLANEHEIGHT 0 0\nARM 0\nDEFSHAPE 0 -1 "
        "-1\n";
    for (const FakePoint& p : points) {
      state += "PT " + std::to_string(p.time) + " " + std::to_string(p.value) +
               " 0 0 " + (p.selected ? "1" : "0") + " 0\n";
    }
    return state + ">";
  }

  // Replaces the selection with exactly the given point ids.
  void Select(std::initializer_list<int> ids) {
    for (FakePoint& p : points) p.selected = false;
    for (int id : ids) points[id].selected = true;
  }

  std::vector<int> Selected() const {
    std::vector<int> ids;
    for (size_t i = 0; i < points.size(); ++i)
      if (points[i].selected) ids.push_back(static_cast<int>(i));
    return ids;
  }

  NiceMock<ReaperApiMock> reaper;
  int noneSelected = 0;
  ConfigVarMap configVars;
  std::vector<FakePoint> points;
  TrackEnvelope* selectedEnv = nullptr;
  double cursor = 0;
  double loopStart = 0;
  double loopEnd = 0;
  double arrangeStart = 0;
  double arrangeEnd = 0;
};

// ---------------------------------------------------------------------------
// Commands: Envelope continuous actions
// ---------------------------------------------------------------------------

// Registration only queues the continuous actions; it must not touch the
// envelope.
TEST_F(BrEnvelopeCommandTest,
       SetEnvPointMouseValueInitRegistersWithoutEditing) {
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);
  SetEnvPointMouseValueInit();
  EXPECT_EQ(points.size(), 4u);
}

// ---------------------------------------------------------------------------
// Commands: Envelopes - Misc
// ---------------------------------------------------------------------------

// user > 0 moves the edit cursor to the first point after the cursor.
TEST_F(BrEnvelopeCommandTest, CursorToEnv1AfterCursorMovesToNextPoint) {
  cursor = 1.5;
  COMMAND_T ct = MakeCommand(1);
  EXPECT_CALL(reaper, SetEditCurPos(DoubleNear(2.0, 1e-9), true, false));
  CursorToEnv1(&ct);
}

// user <= 0 moves the edit cursor to the last point before the cursor.
TEST_F(BrEnvelopeCommandTest, CursorToEnv1BeforeCursorMovesToPreviousPoint) {
  cursor = 2.5;
  COMMAND_T ct = MakeCommand(-1);
  EXPECT_CALL(reaper, SetEditCurPos(DoubleNear(2.0, 1e-9), true, false));
  CursorToEnv1(&ct);
}

// With the cursor beyond the last point the last point is still reached.
TEST_F(BrEnvelopeCommandTest, CursorToEnv1PastLastPointUsesLastPoint) {
  cursor = 10.0;
  COMMAND_T ct = MakeCommand(-1);
  EXPECT_CALL(reaper, SetEditCurPos(DoubleNear(3.0, 1e-9), true, false));
  CursorToEnv1(&ct);
}

TEST_F(BrEnvelopeCommandTest, CursorToEnv1WithoutSelectedEnvelopeDoesNothing) {
  selectedEnv = nullptr;
  COMMAND_T ct = MakeCommand(1);
  EXPECT_CALL(reaper, SetEditCurPos(_, _, _)).Times(0);
  CursorToEnv1(&ct);
}

// user > 0 moves to the first point after the cursor and selects it.
TEST_F(BrEnvelopeCommandTest, CursorToEnv2NextMovesCursorAndSelectsPoints) {
  cursor = 0.5;
  COMMAND_T ct = MakeCommand(1);
  EXPECT_CALL(reaper, SetEditCurPos(DoubleNear(1.0, 1e-9), true, false));
  CursorToEnv2(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));
}

TEST_F(BrEnvelopeCommandTest, CursorToEnv2PreviousMovesCursorToPriorPoint) {
  cursor = 2.5;
  COMMAND_T ct = MakeCommand(-1);
  EXPECT_CALL(reaper, SetEditCurPos(DoubleNear(2.0, 1e-9), true, false));
  CursorToEnv2(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({2}));
}

TEST_F(BrEnvelopeCommandTest, CursorToEnv2WithoutPointsDoesNothing) {
  points.clear();
  COMMAND_T ct = MakeCommand(1);
  EXPECT_CALL(reaper, SetEditCurPos(_, _, _)).Times(0);
  CursorToEnv2(&ct);
}

TEST_F(BrEnvelopeCommandTest, SelNextPrevEnvPointMovesSelectionForward) {
  Select({1});
  COMMAND_T ct = MakeCommand(1);
  SelNextPrevEnvPoint(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({2}));
}

TEST_F(BrEnvelopeCommandTest, SelNextPrevEnvPointMovesSelectionBackward) {
  Select({2});
  COMMAND_T ct = MakeCommand(-1);
  SelNextPrevEnvPoint(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));
}

// There is nothing past the last point, so the selection stays where it is.
TEST_F(BrEnvelopeCommandTest, SelNextPrevEnvPointStopsAtEnds) {
  Select({3});
  COMMAND_T ct = MakeCommand(1);
  SelNextPrevEnvPoint(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({3}));

  Select({0});
  ct = MakeCommand(-1);
  SelNextPrevEnvPoint(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({0}));
}

TEST_F(BrEnvelopeCommandTest, SelNextPrevEnvPointWithoutSelectionDoesNothing) {
  Select({});
  COMMAND_T ct = MakeCommand(1);
  SelNextPrevEnvPoint(&ct);
  EXPECT_TRUE(Selected().empty());
}

TEST_F(BrEnvelopeCommandTest, ExpandEnvSelExtendsRunInBothDirections) {
  Select({1});
  COMMAND_T ct = MakeCommand(1);
  ExpandEnvSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1, 2}));

  Select({1});
  ct = MakeCommand(-1);
  ExpandEnvSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({0, 1}));
}

TEST_F(BrEnvelopeCommandTest, ExpandEnvSelEndAddsPointPastLastSelected) {
  Select({1, 2});
  COMMAND_T ct = MakeCommand(1);
  ExpandEnvSelEnd(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1, 2, 3}));

  Select({1, 2});
  ct = MakeCommand(-1);
  ExpandEnvSelEnd(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({0, 1, 2}));
}

TEST_F(BrEnvelopeCommandTest, ShrinkEnvSelDeselectsRunEdgeInBothDirections) {
  Select({1, 2});
  COMMAND_T ct = MakeCommand(1);
  ShrinkEnvSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));

  Select({1, 2});
  ct = MakeCommand(-1);
  ShrinkEnvSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({2}));
}

TEST_F(BrEnvelopeCommandTest, ShrinkEnvSelEndDeselectsOuterPoint) {
  Select({1, 2});
  COMMAND_T ct = MakeCommand(1);
  ShrinkEnvSelEnd(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));

  Select({1, 2});
  ct = MakeCommand(-1);
  ShrinkEnvSelEnd(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({2}));
}

TEST_F(BrEnvelopeCommandTest, ShiftEnvSelectionMovesEverySelectedPoint) {
  Select({1, 2});
  COMMAND_T ct = MakeCommand(1);
  ShiftEnvSelection(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({2, 3}));

  Select({1, 2});
  ct = MakeCommand(-1);
  ShiftEnvSelection(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({0, 1}));
}

// Grid commands are guarded against an empty envelope; the grid arithmetic
// itself depends on the project's grid settings and is not exercised here.
TEST_F(BrEnvelopeCommandTest, EnvPointsGridWithoutPointsDoesNothing) {
  points.clear();
  COMMAND_T ct = MakeCommand(0);
  EnvPointsGrid(&ct);
  EXPECT_TRUE(points.empty());
}

TEST_F(BrEnvelopeCommandTest, CreateEnvPointsGridWithoutPointsDoesNothing) {
  points.clear();
  COMMAND_T ct = MakeCommand(0);
  CreateEnvPointsGrid(&ct);
  EXPECT_TRUE(points.empty());
}

TEST_F(BrEnvelopeCommandTest,
       PeaksSelectsLocalMaximaAndUnselectsFirstForPlus2) {
  points[0].value = 0.1;
  points[1].value = 0.9;
  points[2].value = 0.2;
  points[3].value = 0.3;
  COMMAND_T ct = MakeCommand(1);
  PeaksDipsEnv(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));

  Select({3});
  ct = MakeCommand(2);
  PeaksDipsEnv(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));
}

TEST_F(BrEnvelopeCommandTest, DipsSelectsLocalMinima) {
  points[0].value = 0.9;
  points[1].value = 0.1;
  points[2].value = 0.5;
  points[3].value = 0.3;
  COMMAND_T ct = MakeCommand(-1);
  PeaksDipsEnv(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1}));
}

// Inside the time selection (user < 0) keeps points in range; user > 0 keeps
// points outside it.
TEST_F(BrEnvelopeCommandTest, SelEnvTimeSelKeepsPointsInsideOrOutsideRange) {
  loopStart = 0.5;
  loopEnd = 2.5;
  Select({0, 1, 2, 3});
  COMMAND_T ct = MakeCommand(-1);
  SelEnvTimeSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({1, 2}));

  Select({0, 1, 2, 3});
  ct = MakeCommand(1);
  SelEnvTimeSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({0, 3}));
}

TEST_F(BrEnvelopeCommandTest, SelEnvTimeSelIgnoresEmptyTimeSelection) {
  loopStart = loopEnd = 1.0;
  Select({0, 1});
  COMMAND_T ct = MakeCommand(-1);
  SelEnvTimeSel(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({0, 1}));
}

TEST_F(BrEnvelopeCommandTest, SetEnvValToNextPrevCopiesNeighbourValue) {
  points[0].value = 0.1;
  points[1].value = 0.9;
  points[2].value = 0.2;
  Select({1});
  COMMAND_T ct = MakeCommand(1);
  SetEnvValToNextPrev(&ct);
  EXPECT_DOUBLE_EQ(points[1].value, 0.2);

  points[1].value = 0.9;
  ct = MakeCommand(-1);
  SetEnvValToNextPrev(&ct);
  EXPECT_DOUBLE_EQ(points[1].value, 0.1);
}

TEST_F(BrEnvelopeCommandTest, SetEnvValToNextPrevCopiesEdgeSelectionValue) {
  points[1].value = 0.9;
  points[2].value = 0.2;
  Select({1, 2});
  COMMAND_T ct = MakeCommand(2);  // last selected point's value
  SetEnvValToNextPrev(&ct);
  EXPECT_DOUBLE_EQ(points[1].value, 0.2);
  EXPECT_DOUBLE_EQ(points[2].value, 0.2);

  points[1].value = 0.9;
  points[2].value = 0.2;
  ct = MakeCommand(-2);  // first selected point's value
  SetEnvValToNextPrev(&ct);
  EXPECT_DOUBLE_EQ(points[1].value, 0.9);
  EXPECT_DOUBLE_EQ(points[2].value, 0.9);
}

TEST_F(BrEnvelopeCommandTest, MoveEnvPointToEditCursorMovesClosestPoint) {
  cursor = 1.4;
  COMMAND_T ct = MakeCommand(0);
  MoveEnvPointToEditCursor(&ct);
  EXPECT_DOUBLE_EQ(points[1].time, 1.4);
  EXPECT_DOUBLE_EQ(points[0].time, 0.0);
}

TEST_F(BrEnvelopeCommandTest,
       MoveEnvPointToEditCursorMovesClosestSelectedPoint) {
  cursor = 2.9;
  Select({0, 3});
  COMMAND_T ct = MakeCommand(1);
  MoveEnvPointToEditCursor(&ct);
  EXPECT_DOUBLE_EQ(points[3].time, 2.9);
  EXPECT_DOUBLE_EQ(points[0].time, 0.0);
}

TEST_F(BrEnvelopeCommandTest,
       MoveEnvPointToEditCursorWithoutPointsDoesNothing) {
  points.clear();
  COMMAND_T ct = MakeCommand(0);
  MoveEnvPointToEditCursor(&ct);
  EXPECT_TRUE(points.empty());
}

// Adds points at both edges of the time selection when none exist there.
TEST_F(BrEnvelopeCommandTest, Insert2EnvPointsTimeSelectionAddsEdgePoints) {
  loopStart = 0.5;
  loopEnd = 2.5;
  COMMAND_T ct = MakeCommand(0);  // selected envelope only
  Insert2EnvPointsTimeSelection(&ct);

  std::vector<double> times;
  for (const FakePoint& p : points) times.push_back(p.time);
  EXPECT_NE(std::find(times.begin(), times.end(), 0.5), times.end());
  EXPECT_NE(std::find(times.begin(), times.end(), 2.5), times.end());
}

TEST_F(BrEnvelopeCommandTest, Insert2EnvPointsTimeSelectionIgnoresTinyRange) {
  loopStart = 1.0;
  loopEnd = 1.0;
  const size_t before = points.size();
  COMMAND_T ct = MakeCommand(0);
  Insert2EnvPointsTimeSelection(&ct);
  EXPECT_EQ(points.size(), before);
}

// Copying only reads the envelope; the envelope must not be modified.
TEST_F(BrEnvelopeCommandTest, CopyEnvPointsDoesNotModifyEnvelope) {
  Select({1});
  EXPECT_CALL(reaper, SetEnvelopePoint(_, _, _, _, _, _, _, _)).Times(0);
  EXPECT_CALL(reaper, DeleteEnvelopePointRange(_, _, _)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  CopyEnvPoints(&ct);
  EXPECT_EQ(points.size(), 4u);
}

// Scales selected volume points by the dB amount encoded in `user` (tenths of
// a dB), so 20 means +2 dB.
TEST_F(BrEnvelopeCommandTest,
       IncreaseDecreaseVolEnvPointsScalesSelectedPoints) {
  points[1].value = 0.5;
  Select({1});
  COMMAND_T ct = MakeCommand(20);
  IncreaseDecreaseVolEnvPoints(&ct);
  EXPECT_NEAR(points[1].value, 0.5 * std::pow(10.0, 2.0 / 20.0), 1e-9);
  EXPECT_DOUBLE_EQ(points[0].value, 0.5);
}

TEST_F(BrEnvelopeCommandTest,
       IncreaseDecreaseVolEnvPointsWithoutSelectionDoesNothing) {
  Select({});
  COMMAND_T ct = MakeCommand(20);
  IncreaseDecreaseVolEnvPoints(&ct);
  for (const FakePoint& p : points) EXPECT_DOUBLE_EQ(p.value, 0.5);
}

TEST_F(BrEnvelopeCommandTest, UnselectEnvelopeClearsEnvelopeContext) {
  EXPECT_CALL(reaper, SetCursorContext(2, nullptr));
  EXPECT_CALL(reaper, UpdateArrange());
  UnselectEnvelope(nullptr);
}

TEST_F(BrEnvelopeCommandTest, UnselectEnvelopeWithoutSelectionDoesNothing) {
  selectedEnv = nullptr;
  EXPECT_CALL(reaper, SetCursorContext(_, _)).Times(0);
  UnselectEnvelope(nullptr);
}

// With no pending "apply next action" request there is nothing to apply.
TEST_F(BrEnvelopeCommandTest,
       ApplyNextCmdToMultiEnvelopesWithoutPendingActionDoesNothing) {
  EXPECT_CALL(reaper, Main_OnCommand(_, _)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  ApplyNextCmdToMultiEnvelopes(&ct);
}

// Saving a selection in a slot and restoring it brings back the same points.
TEST_F(BrEnvelopeCommandTest, SaveAndRestoreEnvSelSlotRoundTripsSelection) {
  Select({1, 2});
  COMMAND_T save = MakeCommand(42);
  SaveEnvSelSlot(&save);

  Select({3});
  COMMAND_T restore = MakeCommand(42);
  RestoreEnvSelSlot(&restore);
  EXPECT_EQ(Selected(), std::vector<int>({1, 2}));
}

TEST_F(BrEnvelopeCommandTest, RestoreEnvSelSlotWithoutSavedSlotDoesNothing) {
  Select({3});
  COMMAND_T ct = MakeCommand(77);
  RestoreEnvSelSlot(&ct);
  EXPECT_EQ(Selected(), std::vector<int>({3}));
}

// ---------------------------------------------------------------------------
// Commands: Envelopes - Visibility
// ---------------------------------------------------------------------------

TEST_F(BrEnvelopeCommandTest, ShowActiveTrackEnvOnlyWithoutTracksDoesNothing) {
  ON_CALL(reaper, CountTracks(_)).WillByDefault(Return(0));
  ON_CALL(reaper, CountSelectedTracks(_)).WillByDefault(Return(0));
  EXPECT_CALL(reaper, SetEnvelopeStateChunk(_, _, _)).Times(0);
  COMMAND_T ct = MakeCommand(1);
  ShowActiveTrackEnvOnly(&ct);
  ct = MakeCommand(-1);
  ShowActiveTrackEnvOnly(&ct);
}

TEST_F(BrEnvelopeCommandTest,
       ShowLastAdjustedSendEnvWithoutLastSendDoesNothing) {
  EXPECT_CALL(reaper, SetEnvelopeStateChunk(_, _, _)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  ShowLastAdjustedSendEnv(&ct);
}

TEST_F(BrEnvelopeCommandTest, ShowHideFxEnvWithoutSelectedTracksDoesNothing) {
  ON_CALL(reaper, CountSelectedTracks(_)).WillByDefault(Return(0));
  EXPECT_CALL(reaper, SetEnvelopeStateChunk(_, _, _)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  ShowHideFxEnv(&ct);
}

TEST_F(BrEnvelopeCommandTest, ShowHideSendEnvWithoutSelectedTracksDoesNothing) {
  ON_CALL(reaper, CountSelectedTracks(_)).WillByDefault(Return(0));
  EXPECT_CALL(reaper, SetEnvelopeStateChunk(_, _, _)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  ShowHideSendEnv(&ct);
}

}  // namespace
