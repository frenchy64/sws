// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Tempo.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "Breeder/BR_EnvelopeUtil.h"
#include "ReaperApiMock.h"
#include "SharedStubs.h"
#include "SwsStubs.h"
#include "TempoStubs.h"

namespace {

TrackEnvelope* const kTempoEnv = reinterpret_cast<TrackEnvelope*>(0x1000);
MediaTrack* const kMaster = reinterpret_cast<MediaTrack*>(0x1001);

struct FakePoint {
  double time;
  double bpm;
  int shape;
  double bezier;
  bool selected;
};

COMMAND_T MakeCommand(int user) {
  COMMAND_T ct = {};
  ct.user = user;
  ct.accel.desc = "SWS/BR: test";
  return ct;
}

std::vector<HWND> destroyedWindows;
std::vector<std::string> shellExecuteUrls;

extern "C" {
int FakeMessageBox(HWND, const char*, const char*, int) { return IDYES; }
void FakeDestroyWindow(HWND hwnd) { destroyedWindows.push_back(hwnd); }
BOOL FakeShellExecute(HWND, const char*, const char* url, const char*,
                      const char*, int) {
  shellExecuteUrls.push_back(url);
  return TRUE;
}
void FakeRefreshToolbar(int) {}
DWORD FakeTempoGetPrivateProfileString(const char*, const char*,
                                       const char* def, char* ret, int retsize,
                                       const char*) {
  std::snprintf(ret, retsize, "%s", def);
  return static_cast<DWORD>(std::strlen(ret));
}
}

// Fake tempo map on the master track. Points are kept in `points`, with the
// first point at time 0 as REAPER requires. Edits go through the same
// envelope API that BR_Envelope uses, so Commit() writes back into `points`.
class TempoTest : public testing::Test {
 protected:
  void SetUp() override {
    using testing::_;
    using testing::Return;
    using testing::StrEq;

    ResetTempoStubs();
    ResetLocalizedDialogs();
    SetEnvelopesLocked(false);
    destroyedWindows.clear();
    shellExecuteUrls.clear();
    shellExecuteUrls.clear();
    MessageBox = &FakeMessageBox;
    DestroyWindow = &FakeDestroyWindow;
    ShellExecute = &FakeShellExecute;
    RefreshToolbar = &FakeRefreshToolbar;
    savedGetPrivateProfileString = GetPrivateProfileString;
    GetPrivateProfileString = &FakeTempoGetPrivateProfileString;
    ON_CALL(reaper, get_ini_file()).WillByDefault(Return("unused.ini"));

    points = {

        {0.0, 120.0, 0, 0.0, false},
        {1.0, 120.0, 0, 0.0, false},
        {2.0, 120.0, 0, 0.0, false},
        {4.0, 120.0, 0, 0.0, false},
    };
    configVars["envclicksegmode"] = 0;
    configVars["pooledenvs"] = 0;
    configVars["tempoenvtimelock"] = 0;
    configVars["itemtimelock"] = 0;

    ON_CALL(reaper, CSurf_TrackFromID(0, false)).WillByDefault(Return(kMaster));
    ON_CALL(reaper, GetTrackEnvelopeByName(kMaster, StrEq("Tempo map")))
        .WillByDefault(Return(kTempoEnv));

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
          if (value) *value = p.bpm;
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
          FakePoint& p = points[idx];
          if (time) p.time = *time;
          if (value) p.bpm = *value;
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

    ON_CALL(reaper, CountTempoTimeSigMarkers(_))
        .WillByDefault(
            [this](ReaProject*) { return static_cast<int>(points.size()); });

    ON_CALL(reaper, GetTempoTimeSigMarker(_, _, _, _, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, int idx, double* timepos, int*,
                              double*, double* bpm, int* num, int* denom,
                              bool* linear) {
          if (idx < 0 || idx >= static_cast<int>(points.size())) return false;
          if (timepos) *timepos = points[idx].time;
          if (bpm) *bpm = points[idx].bpm;
          if (num) *num = 4;
          if (denom) *denom = 4;
          if (linear) *linear = points[idx].shape == LINEAR;
          return true;
        });

    ON_CALL(reaper, GetCursorPositionEx(_)).WillByDefault([this](ReaProject*) {
      return cursor;
    });
    ON_CALL(reaper, GetPlayPositionEx(_)).WillByDefault([this](ReaProject*) {
      return playPosition;
    });
    ON_CALL(reaper, SetEditCurPos2(_, _, _, _))
        .WillByDefault([this](ReaProject*, double time, bool, bool) {
          editCursorSets.push_back(time);
        });

    ON_CALL(reaper, TimeMap_timeToQN_abs(_, _))
        .WillByDefault([](ReaProject*, double time) { return time; });
    ON_CALL(reaper, TimeMap_QNToTime_abs(_, _))
        .WillByDefault([](ReaProject*, double qn) { return qn; });
    ON_CALL(reaper, TimeMap_timeToQN(_)).WillByDefault([](double time) {
      return time;
    });

    // The tempo map's points are read and written as PT lines of its chunk
    ON_CALL(reaper, GetSetObjectState(_, _))
        .WillByDefault([this](void*, const char* chunk) -> char* {
          if (chunk && *chunk == '\0') {
            std::string state = SerializeChunk();
            char* copy = static_cast<char*>(std::malloc(state.size() + 1));
            std::memcpy(copy, state.c_str(), state.size() + 1);
            return copy;
          }
          ParseChunk(chunk);
          return nullptr;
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

  void TearDown() override {
    MessageBox = nullptr;
    DestroyWindow = nullptr;
    ShellExecute = nullptr;
    RefreshToolbar = nullptr;
    GetPrivateProfileString = savedGetPrivateProfileString;
    SetEnvelopesLocked(false);
    ReaperApiMock::Uninstall();
  }

  std::vector<double> Times() const {
    std::vector<double> times;
    for (const FakePoint& p : points) times.push_back(p.time);
    return times;
  }

  void SelectPoints(std::vector<int> ids) {
    for (int id : ids) points[id].selected = true;
  }

  // Chunk line format matches BR_Envelope::EnvPoint: "PT time value shape sig
  // flags partial bezier "tempoStr" metronome1 metronome2"
  std::string SerializeChunk() const {
    std::string chunk = "<TEMPOENVEX\nACT 0 -1\nVIS 1 0 1\nLANEHEIGHT 0 0\n";
    char line[256];
    for (const FakePoint& p : points) {
      std::snprintf(line, sizeof(line),
                    "PT %.12f %.10f %d 0 %d 0 %.8f \"\" 0 0\n", p.time, p.bpm,
                    p.shape, p.selected ? 1 : 0, p.bezier);
      chunk += line;
    }
    return chunk + ">";
  }

  void ParseChunk(const char* chunk) {
    std::vector<FakePoint> parsed;
    std::string state(chunk);
    size_t start = 0;
    while (start < state.size()) {
      size_t end = state.find('\n', start);
      if (end == std::string::npos) end = state.size();
      std::string line = state.substr(start, end - start);
      start = end + 1;
      FakePoint p{};
      int shape = 0, flags = 0;
      if (std::sscanf(line.c_str(), "PT %lf %lf %d %*d %d %*d %lf", &p.time,
                      &p.bpm, &shape, &flags, &p.bezier) == 5) {
        p.shape = shape;
        p.selected = (flags & 1) == 1;
        parsed.push_back(p);
      }
    }
    // REAPER keeps envelope points sorted by time
    std::stable_sort(
        parsed.begin(), parsed.end(),
        [](const FakePoint& a, const FakePoint& b) { return a.time < b.time; });
    points = parsed;
  }

  testing::NiceMock<ReaperApiMock> reaper;
  std::vector<FakePoint> points;
  std::map<std::string, int> configVars;
  decltype(GetPrivateProfileString) savedGetPrivateProfileString = nullptr;
  std::vector<double> editCursorSets;
  double cursor = 0;
  double playPosition = 0;
};

}  // namespace

namespace MoveGridToMouseInit_tests {

TEST(MoveGridToMouseInitTest, RegistersThreeContinuousActions) {
  ResetTempoStubs();
  MoveGridToMouseInit();
  EXPECT_EQ(std::vector<int>({0, 1, 2}), RegisteredContinuousActionIds());
  ResetTempoStubs();
}

}  // namespace MoveGridToMouseInit_tests

namespace MoveGridToEditPlayCursor_tests {

using MoveGridToEditPlayCursorTest = TempoTest;

TEST_F(MoveGridToEditPlayCursorTest, CursorOnGridLeavesMapUnchanged) {
  cursor = 2.0;
  COMMAND_T ct = MakeCommand(0);
  MoveGridToEditPlayCursor(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
  EXPECT_TRUE(editCursorSets.empty());
}

TEST_F(MoveGridToEditPlayCursorTest,
       MovesClosestMarkerToCursorAndMovesEditCursor) {
  points[2].bpm =
      100;       // a legal move needs the neighbours' BPMs to stay in range
  cursor = 1.8;  // closest grid line is 2.0, so the marker at 2.0 moves to 1.8
  COMMAND_T ct = MakeCommand(0);
  MoveGridToEditPlayCursor(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 1.8, 4}), Times());
  EXPECT_EQ(std::vector<double>({1.8}), editCursorSets);
}

TEST_F(MoveGridToEditPlayCursorTest, PlayCursorDoesNotMoveEditCursor) {
  points[2].bpm = 100;
  SetIsPlaying(true);
  playPosition = 1.8;
  COMMAND_T ct = MakeCommand(1);
  MoveGridToEditPlayCursor(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 1.8, 4}), Times());
  EXPECT_TRUE(editCursorSets.empty());
}

}  // namespace MoveGridToEditPlayCursor_tests

namespace MoveTempo_tests {

using MoveTempoTest = TempoTest;

TEST_F(MoveTempoTest, NoSelectionDoesNothing) {
  COMMAND_T ct = MakeCommand(10000);
  MoveTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
}

TEST_F(MoveTempoTest, EmptyMapDoesNothing) {
  points.clear();
  COMMAND_T ct = MakeCommand(10000);
  MoveTempo(&ct);
  EXPECT_TRUE(points.empty());
}

TEST_F(MoveTempoTest, ShiftsSelectedMarkersByUserAmount) {
  points[2].bpm = 100;
  SelectPoints({2});
  COMMAND_T ct = MakeCommand(-2000);  // tDiff = user / 10000 = -0.2 s
  MoveTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 1.8, 4}), Times());
}

TEST_F(MoveTempoTest, FirstPointIsNeverMoved) {
  SelectPoints({0});
  COMMAND_T ct = MakeCommand(-1000);
  MoveTempo(&ct);
  EXPECT_DOUBLE_EQ(0.0, points[0].time);
}

TEST_F(MoveTempoTest, ClosestModeMovesNearestMarkerToCursor) {
  points[2].bpm = 100;
  cursor = 1.8;
  COMMAND_T ct = MakeCommand(3);
  MoveTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 1.8, 4}), Times());
  EXPECT_EQ(std::vector<double>({1.8}), editCursorSets);
}

}  // namespace MoveTempo_tests

namespace DeleteTempo_tests {

using DeleteTempoTest = TempoTest;

TEST_F(DeleteTempoTest, RemovesSelectedMarkersExceptFirst) {
  SelectPoints({0, 2});
  COMMAND_T ct = MakeCommand(0);
  DeleteTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 4}), Times());
}

TEST_F(DeleteTempoTest, NothingSelectedDoesNothing) {
  COMMAND_T ct = MakeCommand(0);
  DeleteTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
}

TEST_F(DeleteTempoTest, LockedMapIsNotChanged) {
  SelectPoints({2});
  SetEnvelopesLocked(true);
  COMMAND_T ct = MakeCommand(0);
  DeleteTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
}

}  // namespace DeleteTempo_tests

namespace DeleteTempoPreserveItems_tests {

using DeleteTempoPreserveItemsTest = TempoTest;

TEST_F(DeleteTempoPreserveItemsTest, NothingSelectedDoesNothing) {
  COMMAND_T ct = MakeCommand(0);
  DeleteTempoPreserveItems(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
}

TEST_F(DeleteTempoPreserveItemsTest, RemovesSelectedMarkers) {
  SelectPoints({2});
  COMMAND_T ct = MakeCommand(0);
  DeleteTempoPreserveItems(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 4}), Times());
}

}  // namespace DeleteTempoPreserveItems_tests

namespace TempoAtGrid_tests {

using TempoAtGridTest = TempoTest;

TEST_F(TempoAtGridTest, NothingSelectedDoesNothing) {
  COMMAND_T ct = MakeCommand(0);
  TempoAtGrid(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
  EXPECT_TRUE(StretchMarkersInserted().empty());
}

TEST_F(TempoAtGridTest, AddsMarkersOnGridLinesInsideSelectedSegment) {
  SelectPoints({0});  // segment 0..1 has no grid line strictly inside it
  COMMAND_T ct = MakeCommand(0);
  TempoAtGrid(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());

  SelectPoints({2});  // segment 2..4 covers grid lines 3
  ct = MakeCommand(0);
  TempoAtGrid(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 3, 4}), Times());
  EXPECT_EQ(std::vector<double>({3}), StretchMarkersInserted());
}

}  // namespace TempoAtGrid_tests

namespace SelectMovePartialTimeSig_tests {

using SelectMovePartialTimeSigTest = TempoTest;

TEST_F(SelectMovePartialTimeSigTest,
       SelectClearsSelectionWithoutPartialTimeSigs) {
  SelectPoints({1, 2});
  COMMAND_T ct = MakeCommand(0);
  SelectMovePartialTimeSig(&ct);
  for (const FakePoint& p : points) EXPECT_FALSE(p.selected);
}

}  // namespace SelectMovePartialTimeSig_tests

namespace TempoShape_tests {

using TempoShapeTest = TempoTest;

TEST_F(TempoShapeTest, LinearLeavesMapUnchangedWithoutSelection) {
  COMMAND_T ct = MakeCommand(0);
  TempoShapeLinear(&ct);
  for (const FakePoint& p : points) EXPECT_EQ(LINEAR, p.shape);
}

TEST_F(TempoShapeTest, LinearConvertsSelectedSquareMarker) {
  points[2].shape = SQUARE;
  SelectPoints({2});
  COMMAND_T ct = MakeCommand(0);
  TempoShapeLinear(&ct);
  EXPECT_EQ(LINEAR, points[2].shape);
}

TEST_F(TempoShapeTest, SquareLeavesMapUnchangedWithoutSelection) {
  COMMAND_T ct = MakeCommand(0);
  TempoShapeSquare(&ct);
  for (const FakePoint& p : points) EXPECT_EQ(LINEAR, p.shape);
}

TEST_F(TempoShapeTest, SquareConvertsSelectedLinearMarker) {
  SelectPoints({2});
  COMMAND_T ct = MakeCommand(0);
  TempoShapeSquare(&ct);
  EXPECT_EQ(SQUARE, points[2].shape);
}

}  // namespace TempoShape_tests

namespace EditTempo_tests {

using EditTempoTest = TempoTest;

TEST_F(EditTempoTest, NothingSelectedDoesNothing) {
  COMMAND_T ct = MakeCommand(10050);
  EditTempo(&ct);
  EXPECT_DOUBLE_EQ(120.0, points[2].bpm);
}

TEST_F(EditTempoTest, AddsBpmDeltaToSelectedMarker) {
  SelectPoints({2});
  COMMAND_T ct =
      MakeCommand(10050);  // first digit 1 selects a BPM delta of 10.05
  EditTempo(&ct);
  EXPECT_NEAR(130.05, points[2].bpm, 1e-6);
}

}  // namespace EditTempo_tests

namespace EditTempoGradual_tests {

using EditTempoGradualTest = TempoTest;

TEST_F(EditTempoGradualTest, NothingSelectedDoesNothing) {
  COMMAND_T ct = MakeCommand(10050);
  EditTempoGradual(&ct);
  EXPECT_DOUBLE_EQ(120.0, points[2].bpm);
}

TEST_F(EditTempoGradualTest, RaisesSelectedMarkerBpm) {
  SelectPoints({2});
  COMMAND_T ct = MakeCommand(10050);
  EditTempoGradual(&ct);
  EXPECT_GT(points[2].bpm, 120.0);
}

}  // namespace EditTempoGradual_tests

namespace TempoWindows_tests {

using TempoWindowsTest = TempoTest;

TEST_F(TempoWindowsTest, WindowsAreHiddenByDefault) {
  EXPECT_EQ(0, IsConvertMarkersToTempoVisible(nullptr));
  EXPECT_EQ(0, IsSelectAdjustTempoVisible(nullptr));
  EXPECT_EQ(0, IsTempoShapeOptionsVisible(nullptr));
}

TEST_F(TempoWindowsTest, ConvertMarkersDialogTogglesOpenAndClosed) {
  COMMAND_T ct = MakeCommand(0);
  ConvertMarkersToTempoDialog(&ct);
  EXPECT_NE(0, IsConvertMarkersToTempoVisible(&ct));
  ConvertMarkersToTempoDialog(&ct);
  EXPECT_EQ(0, IsConvertMarkersToTempoVisible(&ct));
  EXPECT_EQ(1u, destroyedWindows.size());
}

TEST_F(TempoWindowsTest, SelectAdjustDialogTogglesOpenAndClosed) {
  COMMAND_T ct = MakeCommand(0);
  SelectAdjustTempoDialog(&ct);
  EXPECT_NE(0, IsSelectAdjustTempoVisible(&ct));
  SelectAdjustTempoDialog(&ct);
  EXPECT_EQ(0, IsSelectAdjustTempoVisible(&ct));
  EXPECT_EQ(1u, destroyedWindows.size());
}

TEST_F(TempoWindowsTest, TempoShapeOptionsDialogTogglesOpenAndClosed) {
  COMMAND_T ct = MakeCommand(0);
  TempoShapeOptionsDialog(&ct);
  EXPECT_NE(0, IsTempoShapeOptionsVisible(&ct));
  TempoShapeOptionsDialog(&ct);
  EXPECT_EQ(0, IsTempoShapeOptionsVisible(&ct));
  EXPECT_EQ(1u, destroyedWindows.size());
}

TEST_F(TempoWindowsTest, RandomizeDialogIsModalAndLeavesNoWindow) {
  COMMAND_T ct = MakeCommand(0);
  RandomizeTempoDialog(&ct);
  EXPECT_EQ(1, LocalizedDialogCount(1));
  EXPECT_EQ(0, LocalizedDialogCount(0));
  EXPECT_TRUE(destroyedWindows.empty());
}

}  // namespace TempoWindows_tests

namespace OpenTempoWiki_tests {

using OpenTempoWikiTest = TempoTest;

TEST_F(OpenTempoWikiTest, OpensTheSwsTempoWikiPage) {
  COMMAND_T ct = MakeCommand(0);
  OpenTempoWiki(&ct);
  ASSERT_EQ(1u, shellExecuteUrls.size());
  EXPECT_EQ("http://wiki.cockos.com/wiki/index.php/Tempo_manipulation_with_SWS",
            shellExecuteUrls[0]);
}

}  // namespace OpenTempoWiki_tests
