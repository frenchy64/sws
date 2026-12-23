// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "Breeder/BR_Tempo.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "Breeder/BR_EnvelopeUtil.h"
#include "Breeder/BR_Util.h"
#include "ReaperApiMock.h"
#include "SharedStubs.h"

namespace {

TrackEnvelope* const kTempoEnv = reinterpret_cast<TrackEnvelope*>(0x1000);
MediaTrack* const kMaster = reinterpret_cast<MediaTrack*>(0x1001);

struct FakePoint {
  double time;
  double bpm;
  int shape;
  double bezier;
  bool selected;
  int partial =
      0;  // chunk flags word; bit 1 (&2) set = marker does not set tempo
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

// Arrange geometry for the mouse tests: 100 px per second, starting at 0.
const double kArrangeZoom = 100.0;
HWND const kArrangeWnd = reinterpret_cast<HWND>(0x2000);
const int kMainArrangeId = 0x3E8;  // WndControlIDs::main_arrange
double fakeCursorTime = 0;
double fakeArrangeStart = 0;
HWND FakeMouseGetDlgItem(HWND, int id) {
  return id == kMainArrangeId ? kArrangeWnd : nullptr;
}
HWND FakeMouseGetParent(HWND) { return nullptr; }
void FakeMouseGetCursorPos(POINT* pt) {
  pt->x = static_cast<LONG>(
      std::lround((fakeCursorTime - fakeArrangeStart) * kArrangeZoom));
  pt->y = 100;
}
void FakeMouseScreenToClient(HWND, POINT*) {}
bool FakeMouseGetWindowRect(HWND, RECT* r) {
  *r = RECT{0, 0, 2000, 1000};
  return true;
}
void FakeMouseGetClientRect(HWND, RECT* r) { *r = RECT{0, 0, 2000, 1000}; }
HWND FakeMouseWindowFromPoint(POINT) { return kArrangeWnd; }
BOOL FakeMouseCoolSBGetScrollInfo(HWND, int, LPSCROLLINFO si) {
  if (si) si->nPos = si->nPage = 0;
  return TRUE;
}
void FakeGetSetArrangeView2(ReaProject*, bool, int, int, double* start,
                            double* end) {
  if (start) *start = fakeArrangeStart;
  if (end) *end = fakeArrangeStart + 2000 / kArrangeZoom;
}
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

    ResetLocalizedDialogs();
    InstallFakeSwellDialogs();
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
    SetConfigVar(configVars, "envclicksegmode", 0);
    SetConfigVar(configVars, "pooledenvs", 0);
    SetConfigVar(configVars, "tempoenvtimelock", 0);
    SetConfigVar(configVars, "itemtimelock", 0);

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

    ON_CALL(reaper, Envelope_Evaluate(_, _, _, _, _, _, _, _))
        .WillByDefault([](TrackEnvelope*, double, double, int, double* value,
                          double*, double*, double*) {
          if (value) *value = 120.0;
          return 1;
        });
    ON_CALL(reaper, ScaleFromEnvelopeMode(_, _))
        .WillByDefault([](int, double value) { return value; });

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
          auto dbl = doubleConfigVars.find(name);
          if (dbl != doubleConfigVars.end()) {
            if (size) *size = sizeof(double);
            return &dbl->second;
          }
          if (size) *size = sizeof(int);
          return &configVars[name];
        });

    // A grid line every 2 quarter notes, i.e. every second at 120 BPM
    doubleConfigVars["projgriddiv"] = 2.0;

    ON_CALL(reaper, TimeMap_timeToQN(_)).WillByDefault([this](double time) {
      return TimeToQN(time);
    });
    ON_CALL(reaper, TimeMap_timeToQN_abs(_, _))
        .WillByDefault(
            [this](ReaProject*, double time) { return TimeToQN(time); });
    ON_CALL(reaper, TimeMap_QNToTime(_)).WillByDefault([this](double qn) {
      return QNToTime(qn);
    });
    ON_CALL(reaper, TimeMap_QNToTime_abs(_, _))
        .WillByDefault([this](ReaProject*, double qn) { return QNToTime(qn); });
    ON_CALL(reaper, TimeMap2_timeToBeats(_, _, _, _, _, _))
        .WillByDefault([this](ReaProject*, double time, int* measures, int* cml,
                              double* fullBeats, int* cdenom) {
          const double qn = TimeToQN(time);
          if (measures) *measures = static_cast<int>(std::floor(qn / 4));
          if (cml) *cml = 4;
          if (fullBeats) *fullBeats = qn;
          if (cdenom) *cdenom = 4;
          return std::fmod(qn, 4.0);
        });
    ON_CALL(reaper, TimeMap_GetTimeSigAtTime(_, _, _, _, _))
        .WillByDefault([](ReaProject*, double, int* num, int* den, double*) {
          if (num) *num = 4;
          if (den) *den = 4;
        });
    ON_CALL(reaper, TimeMap2_beatsToTime(_, _, _))
        .WillByDefault([this](ReaProject*, double beats, const int* measures) {
          return QNToTime((measures ? *measures * 4.0 : 0.0) + beats);
        });
    ON_CALL(reaper, SnapToGrid(_, _))
        .WillByDefault([this](ReaProject*, double time) {
          auto grid = doubleConfigVars.find("projgriddiv");
          const double div =
              grid != doubleConfigVars.end() ? grid->second : MAX_GRID_DIV;
          return QNToTime(std::round(TimeToQN(time) / div) * div);
        });

    ReaperApiMock::Install(reaper);
  }

  void TearDown() override {
    MessageBox = nullptr;
    DestroyWindow = nullptr;
    ShellExecute = nullptr;
    RefreshToolbar = nullptr;
    GetPrivateProfileString = savedGetPrivateProfileString;
    UninstallFakeSwellDialogs();
    ReaperApiMock::Uninstall();
  }

  // Quarter-note position of a time on the fake tempo map. Each point's bpm
  // holds until the next point.
  double TimeToQN(double time) const {
    double qn = 0;
    for (size_t i = 0; i < points.size(); ++i) {
      const double start = points[i].time;
      if (time <= start) break;
      const double end =
          i + 1 < points.size() ? std::min(time, points[i + 1].time) : time;
      qn += (end - start) * points[i].bpm / 60.0;
    }
    return qn;
  }

  double QNToTime(double qn) const {
    for (size_t i = 0; i + 1 < points.size(); ++i) {
      const double segQN =
          (points[i + 1].time - points[i].time) * points[i].bpm / 60.0;
      if (qn <= segQN) return points[i].time + qn * 60.0 / points[i].bpm;
      qn -= segQN;
    }
    const FakePoint& last = points.back();
    return last.time + qn * 60.0 / last.bpm;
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
                    "PT %.12f %.10f %d 0 %d %d %.8f \"\" 0 0\n", p.time, p.bpm,
                    p.shape, p.selected ? 1 : 0, p.partial, p.bezier);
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
      if (std::sscanf(line.c_str(), "PT %lf %lf %d %*d %d %d %lf", &p.time,
                      &p.bpm, &shape, &flags, &p.partial, &p.bezier) == 6) {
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
  ConfigVarMap configVars;
  std::map<std::string, double> doubleConfigVars;
  decltype(GetPrivateProfileString) savedGetPrivateProfileString = nullptr;
  std::vector<double> editCursorSets;
  double cursor = 0;
  double playPosition = 0;
};

}  // namespace

namespace MoveGridToMouseInit_tests {

TEST_F(TempoTest, RegistersSevenContinuousActions) {
  std::vector<std::string> ids;
  int nextCmd = 1000;
  ON_CALL(reaper, plugin_register(testing::StrEq("command_id"), testing::_))
      .WillByDefault([&](const char*, void* id) {
        ids.push_back(static_cast<const char*>(id));
        return nextCmd++;
      });
  ON_CALL(reaper, plugin_register(testing::StrEq("gaccel"), testing::_))
      .WillByDefault(testing::Return(1));

  MoveGridToMouseInit();
  EXPECT_THAT(ids, testing::ElementsAre(
                       "BR_MOVE_CLOSEST_TEMPO_MOUSE",
                       "BR_MOVE_CLOSEST_TEMPO_MOUSE_RELATIVE",
                       "BR_MOVE_CLOSEST_TEMPO_MOUSE_EDIT_CURSOR",
                       "BR_MOVE_GRID_TO_MOUSE", "BR_MOVE_M_GRID_TO_MOUSE",
                       "BR_MOVE_GRID_TO_MOUSE_SET_TEMPO",
                       "BR_MOVE_M_GRID_TO_MOUSE_SET_TEMPO"));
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
  ON_CALL(reaper, GetPlayStateEx(testing::_)).WillByDefault(testing::Return(1));
  playPosition = 1.8;
  COMMAND_T ct = MakeCommand(1);
  MoveGridToEditPlayCursor(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 1.8, 4}), Times());
  EXPECT_TRUE(editCursorSets.empty());
}

TEST_F(MoveGridToEditPlayCursorTest, SetTempoGridMovedMarkerTakesNewTempoWhenNoneFollows) {
  points[1].shape = SQUARE;  // the anchor before the moved marker is square
  points[2].partial = 2;  // bar 2 is time signature only, and so is everything after it
  points[3].partial = 2;
  cursor = 1.8;
  COMMAND_T ct = MakeCommand(10);  // move closest grid line to edit cursor, setting new tempo
  MoveGridToEditPlayCursor(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 1.8, 4}), Times());
  EXPECT_EQ(0, points[2].partial);
  EXPECT_NEAR(120.0 * (2.0 - 1.0) / (1.8 - 1.0), points[2].bpm, 1e-6);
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

TEST_F(MoveTempoTest, ClosestModeSkipsTimeSigOnlyMarkerWhenMovingToCursor) {
  // "1 setup.RPP" layout: bar 2 is time signature only, so bar 1 sets the tempo
  // of the segment before bar 3
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 3},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: sets tempo
  };
  cursor = 8.0;  // bar 5 at 120 BPM
  COMMAND_T ct = MakeCommand(3);
  MoveTempo(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(60.0, points[0].bpm, 1e-6);
  // Bar 2 keeps its bar position (4 quarter notes = 4 s at 60 BPM), as in "2.1
  // problem.RPP"
  EXPECT_NEAR(4.0, points[1].time, 1e-6);
  EXPECT_NEAR(60.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(8.0, points[2].time, 1e-6);
  EXPECT_DOUBLE_EQ(120.0, points[2].bpm);
  EXPECT_EQ(std::vector<double>({8.0}), editCursorSets);
}

TEST_F(MoveTempoTest, ClosestModeMakesMovedTimeSigOnlyMarkerSetTempo) {
  // "2.2 move time sig problem.RPP": moving bar 2 (time signature only) to 2.5s
  // slows bar 1 to 96 BPM and bar 2 must take over the tempo of its segment
  // (flag 2 cleared), so bar 3 stays at 4 s / 8 quarter notes
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 3},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: sets tempo
  };
  cursor = 2.5;
  COMMAND_T ct = MakeCommand(3);
  MoveTempo(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(96.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.5, points[1].time, 1e-6);
  EXPECT_EQ(1, points[1].partial);  // keeps time signature, now sets tempo
  EXPECT_NEAR(160.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(4.0, points[2].time, 1e-6);
  EXPECT_DOUBLE_EQ(120.0, points[2].bpm);
  EXPECT_EQ(std::vector<double>({2.5}), editCursorSets);
}

TEST_F(MoveTempoTest, ClosestModeMovedTimeSigOnlyMarkerAlwaysSetsTempo) {
  // "2.3 should not set tempo.RPP" is superseded: a moved time signature only
  // marker always sets tempo, even with no tempo marker after it, so it stays
  // put when a later grid line is moved
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 3},  // bar 2: time signature only
  };
  cursor = 4.0;
  COMMAND_T ct = MakeCommand(3);
  MoveTempo(&ct);

  ASSERT_EQ(2u, points.size());
  EXPECT_NEAR(60.0, points[0].bpm, 1e-6);  // bar 2 keeps its 4 quarter notes
  EXPECT_NEAR(4.0, points[1].time, 1e-6);
  EXPECT_EQ(1, points[1].partial);  // sets tempo
  EXPECT_EQ(std::vector<double>({4.0}), editCursorSets);
}

TEST_F(MoveTempoTest,
       ClosestModeMovedTimeSigOnlyMarkerStaysPutWhenLaterGridMoves) {
  // Bar 2 sets tempo once moved, so moving bar 3 later must not move bar 2
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 3},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: sets tempo
  };
  cursor = 2.5;
  COMMAND_T ct = MakeCommand(3);
  MoveTempo(&ct);
  const double movedBar2Time = points[1].time;

  cursor = 5.0;
  ct = MakeCommand(3);
  MoveTempo(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(2.5, movedBar2Time, 1e-6);
  EXPECT_NEAR(movedBar2Time, points[1].time, 1e-6);
  EXPECT_EQ(1, points[1].partial);
}

TEST_F(MoveTempoTest, ClosestModeMovesTimeSigOnlyMarkersAfterwardsAsWell) {
  // Time signature only markers after the moved one keep their bar position
  // in the segment that the moved marker now sets
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 3},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 3},  // bar 3: time signature only
  };
  cursor = 2.5;
  COMMAND_T ct = MakeCommand(3);
  MoveTempo(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(96.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.5, points[1].time, 1e-6);
  EXPECT_EQ(1, points[1].partial);
  EXPECT_NEAR(4.5, points[2].time,
              1e-6);  // bar 3 is 4 quarter notes after bar 2 at 120 BPM
  EXPECT_EQ(3, points[2].partial);
}

TEST_F(MoveTempoTest, RelativeModeWithoutSelectedTempoDoesNothing) {
  cursor = 12.0;
  COMMAND_T ct = MakeCommand(4);
  MoveTempo(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
}

TEST_F(MoveTempoTest, RelativeModeMovesTargetKeepingPointsInBetweenBar) {
  // "1 setup anchor.rpp" with bar 1 selected as the anchor, edit cursor at 12 s
  // gives "2 expected behavior selected anchor.rpp": bar 1 slows to 60 BPM,
  // bar 2 keeps its 4 quarter notes and takes the tempo of its segment (30
  // BPM), and bar 3 lands on the cursor
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: anchor
      {2.0, 60.0, SQUARE, 0.0, false, 1},   // bar 2: sets tempo, in between
      {6.0, 120.0, SQUARE, 0.0, false, 1},  // bar 3: closest to the cursor
  };
  SelectPoints({0});
  cursor = 12.0;
  COMMAND_T ct = MakeCommand(4);
  MoveTempo(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(60.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(4.0, points[1].time, 1e-6);
  EXPECT_NEAR(30.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(12.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
  EXPECT_EQ(std::vector<double>({12.0}), editCursorSets);
}

TEST_F(MoveTempoTest,
       RelativeModeKeepsTimeSigOnlyMarkerBetweenAnchorAndTarget) {
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, false, 3},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 1},  // bar 3: closest to the cursor
  };
  SelectPoints({0});
  cursor = 8.0;
  COMMAND_T ct = MakeCommand(4);
  MoveTempo(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(60.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(4.0, points[1].time, 1e-6);  // bar 2 keeps its 4 quarter notes
  EXPECT_EQ(3, points[1].partial);         // and stays time signature only
  EXPECT_NEAR(8.0, points[2].time, 1e-6);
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
  SetEnvelopesLocked(configVars, true);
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

using testing::_;
using testing::Return;

// Stretch markers are written through the REAPER take API, so the fixture
// provides one item from 0 to 10 s at unit playrate. Markers therefore land at
// their grid positions.
class FakePcmSource : public PCM_source {
 public:
  PCM_source* Duplicate() override { return nullptr; }
  bool IsAvailable() override { return true; }
  const char* GetType() override { return "WAVE"; }
  bool SetFileName(const char*) override { return false; }
  int GetNumChannels() override { return 2; }
  double GetSampleRate() override { return 44100; }
  double GetLength() override { return 10; }
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t*) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t*) override {}
  void SaveState(ProjectStateContext*) override {}
  int LoadState(const char*, ProjectStateContext*) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}
};

class TempoAtGridTest : public TempoTest {
 protected:
  void SetUp() override {
    TempoTest::SetUp();
    ON_CALL(reaper, CountMediaItems(_)).WillByDefault(Return(1));
    ON_CALL(reaper, GetMediaItem(_, 0)).WillByDefault(Return(item));
    ON_CALL(reaper, CountTakes(item)).WillByDefault(Return(1));
    ON_CALL(reaper, GetMediaItemTake(item, 0)).WillByDefault(Return(take));
    ON_CALL(reaper, GetMediaItemTake_Source(take))
        .WillByDefault(Return(&source));
    ON_CALL(reaper, GetMediaItemTakeInfo_Value(take, _))
        .WillByDefault(Return(1.0));
    ON_CALL(reaper, GetMediaItemInfo_Value(item, _))
        .WillByDefault([](MediaItem*, const char* name) {
          return std::strcmp(name, "D_LENGTH") == 0 ? 10.0 : 0.0;
        });
  }

  int itemTag = 0;
  int takeTag = 0;
  MediaItem* item = reinterpret_cast<MediaItem*>(&itemTag);
  MediaItem_Take* take = reinterpret_cast<MediaItem_Take*>(&takeTag);
  FakePcmSource source;
};

TEST_F(TempoAtGridTest, NothingSelectedDoesNothing) {
  EXPECT_CALL(reaper, SetTakeStretchMarker(_, _, _, _)).Times(0);
  COMMAND_T ct = MakeCommand(0);
  TempoAtGrid(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());
}

TEST_F(TempoAtGridTest, AddsMarkersOnGridLinesInsideSelectedSegment) {
  EXPECT_CALL(reaper, SetTakeStretchMarker(take, -1, testing::DoubleEq(3.0), _))
      .Times(1);

  SelectPoints({0});  // segment 0..1 has no grid line strictly inside it
  COMMAND_T ct = MakeCommand(0);
  TempoAtGrid(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 4}), Times());

  SelectPoints({2});  // segment 2..4 covers grid lines 3
  ct = MakeCommand(0);
  TempoAtGrid(&ct);
  EXPECT_EQ(std::vector<double>({0, 1, 2, 3, 4}), Times());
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

namespace MoveGridToMouse_tests {

// Drives MoveGridToMouse through a fake arrange window where the cursor's time
// is fakeCursorTime.
class MoveGridToMouseTest : public TempoTest {
 protected:
  void SetUp() override {
    TempoTest::SetUp();
    ON_CALL(reaper, GetHZoomLevel())
        .WillByDefault(testing::Return(kArrangeZoom));

    savedGetCursorPos = GetCursorPos;
    savedGetDlgItem = GetDlgItem;
    savedGetParent = GetParent;
    savedGetWindowRect = GetWindowRect;
    savedGetClientRect = GetClientRect;
    savedScreenToClient = ScreenToClient;
    savedWindowFromPoint = WindowFromPoint;
    savedCoolSBGetScrollInfo = CoolSB_GetScrollInfo;
    savedGetSetArrangeView2 = GetSet_ArrangeView2;

    GetCursorPos = &FakeMouseGetCursorPos;
    GetDlgItem = &FakeMouseGetDlgItem;
    GetParent = &FakeMouseGetParent;
    GetWindowRect = &FakeMouseGetWindowRect;
    GetClientRect = &FakeMouseGetClientRect;
    ScreenToClient = &FakeMouseScreenToClient;
    WindowFromPoint = &FakeMouseWindowFromPoint;
    CoolSB_GetScrollInfo = &FakeMouseCoolSBGetScrollInfo;
    GetSet_ArrangeView2 = &FakeGetSetArrangeView2;
    fakeCursorTime = 0;
    fakeArrangeStart = 0;
  }

  void TearDown() override {
    COMMAND_T ct = MakeCommand(1);
    MoveGridInit(&ct, false);  // release the tempo map cached between calls

    GetCursorPos = savedGetCursorPos;
    GetDlgItem = savedGetDlgItem;
    GetParent = savedGetParent;
    GetWindowRect = savedGetWindowRect;
    GetClientRect = savedGetClientRect;
    ScreenToClient = savedScreenToClient;
    WindowFromPoint = savedWindowFromPoint;
    CoolSB_GetScrollInfo = savedCoolSBGetScrollInfo;
    GetSet_ArrangeView2 = savedGetSetArrangeView2;
    TempoTest::TearDown();
  }

  decltype(GetCursorPos) savedGetCursorPos = nullptr;
  decltype(GetDlgItem) savedGetDlgItem = nullptr;
  decltype(GetParent) savedGetParent = nullptr;
  decltype(GetWindowRect) savedGetWindowRect = nullptr;
  decltype(GetClientRect) savedGetClientRect = nullptr;
  decltype(ScreenToClient) savedScreenToClient = nullptr;
  decltype(WindowFromPoint) savedWindowFromPoint = nullptr;
  decltype(CoolSB_GetScrollInfo) savedCoolSBGetScrollInfo = nullptr;
  decltype(GetSet_ArrangeView2) savedGetSetArrangeView2 = nullptr;
};

TEST_F(MoveGridToMouseTest,
       DraggingGridOnTempoMarkerChangesTempoBeforeTimeSigOnlyMarker) {
  // Bar 2 is time signature only, so the tempo of bar 3's segment comes from
  // bar 1
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 120.0, LINEAR, 0.0, false, 2},  // bar 2: time signature only
      {4.0, 120.0, LINEAR, 0.0, false, 0},  // bar 3: sets tempo
  };
  COMMAND_T ct = MakeCommand(1);  // move closest grid line

  fakeCursorTime = 4.1;  // grabs bar 3 at grid line 4.0
  MoveGridToMouse(&ct);
  fakeCursorTime = 8.1;  // drags bar 3 to about double its position
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(8.1, points[2].time, 1e-6);
  EXPECT_NEAR(120.0 * 4.0 / 8.1, points[0].bpm, 1e-6);
  // Bar 2 keeps its 4 quarter notes, so it moves with the new bar 1 tempo
  const double bar1Bpm = 120.0 * 4.0 / 8.1;
  EXPECT_NEAR(4.0 * 60.0 / bar1Bpm, points[1].time, 1e-6);
  EXPECT_NEAR(bar1Bpm, points[1].bpm, 1e-6);
  EXPECT_DOUBLE_EQ(120.0, points[2].bpm);
}

TEST_F(MoveGridToMouseTest,
       SetTempoGridMovedMarkerTakesNewTempoWhenNoneFollows) {
  // Bar 2 is time signature only and nothing after it sets tempo. Setting tempo
  // makes it play at the new tempo of bar 1's segment, so later bars follow it
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 90.0, SQUARE, 0.0, false, 2},   // bar 2: time signature only
  };
  COMMAND_T ct = MakeCommand(11);  // move closest grid line, setting new tempo

  fakeCursorTime = 2.1;  // grabs bar 2 on its grid line
  MoveGridToMouse(&ct);
  fakeCursorTime = 3.1;  // drags bar 2 right
  MoveGridToMouse(&ct);

  ASSERT_EQ(2u, points.size());
  EXPECT_NEAR(3.1, points[1].time, 1e-6);
  const double newBpm = 120.0 * 2.0 / 3.1;
  EXPECT_NEAR(newBpm, points[0].bpm, 1e-6);
  EXPECT_NEAR(newBpm, points[1].bpm, 1e-6);
  EXPECT_EQ(0, points[1].partial);
}

TEST_F(MoveGridToMouseTest,
       SetTempoGridKeepsFollowingMarkerTempoWhenOneFollows) {
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 2},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: sets tempo
  };
  COMMAND_T ct = MakeCommand(11);  // move closest grid line, setting new tempo

  fakeCursorTime = 2.1;  // grabs bar 2 on its grid line
  MoveGridToMouse(&ct);
  fakeCursorTime = 1.6;  // drags bar 2 left
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(1.6, points[1].time, 1e-6);
  // Bar 3 is still a tempo marker, so bar 2's tempo is set by the segment up to it
  EXPECT_NEAR(120.0 * 2.0 / 2.4, points[1].bpm, 1e-6);
  EXPECT_NEAR(120.0 * 2.0 / 1.6, points[0].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingLockedMarkerBeforeBar1AndBackCreatesNoNewPoint) {

  // "2.4 extra point created.RPP": the arrange is scrolled so negative time is
  // visible. Grabbing bar 2 without moving it must keep bar 2 locked, so
  // dragging before bar 1 and back right moves bar 2 instead of creating a new
  // marker between bars 1 and 2
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 2},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: sets tempo
  };
  fakeArrangeStart = -1.0;
  COMMAND_T ct = MakeCommand(1);  // move closest grid line

  fakeCursorTime = 2.0;  // grabs bar 2 on its grid line, no move yet
  MoveGridToMouse(&ct);
  fakeCursorTime = -0.5;  // drags bar 2 before bar 1
  MoveGridToMouse(&ct);
  fakeCursorTime = 1.0;  // drags back right onto an empty grid line
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(1.0, points[1].time, 1e-6);
  EXPECT_NEAR(120.0 * 2.0 / 1.0, points[0].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingLockedMarkerIntoTcpAndBackCreatesNoNewPoint) {
  // Dragging over the TCP (outside the arrange) must not end the action or
  // release the grabbed marker, otherwise moving back right creates a new one
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 2},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: sets tempo
  };
  COMMAND_T ct = MakeCommand(1);  // move closest grid line

  fakeCursorTime = 2.0;  // grabs bar 2 on its grid line, no move yet
  MoveGridToMouse(&ct);
  fakeCursorTime = -0.5;  // over the TCP
  MoveGridToMouse(&ct);
  fakeCursorTime = 1.0;  // back in the arrange
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(1.0, points[1].time, 1e-6);
  EXPECT_NEAR(120.0 * 2.0 / 1.0, points[0].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToSelectedAnchorMovesItsSegments) {
  // Same edit as the edit cursor version: bar 1 is the selected anchor, bar 3
  // is dragged from 6 s to 12 s
  points = {
      {0.0, 120.0, SQUARE, 0.0, true, 1},   // bar 1: anchor
      {2.0, 60.0, SQUARE, 0.0, false, 1},   // bar 2: in between
      {6.0, 120.0, SQUARE, 0.0, false, 1},  // bar 3: dragged
  };
  COMMAND_T ct = MakeCommand(3);  // closest tempo marker relative to anchor

  fakeCursorTime = 6.0;  // grabs bar 3
  MoveGridToMouse(&ct);
  fakeCursorTime = 12.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(60.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(4.0, points[1].time, 1e-6);
  EXPECT_NEAR(30.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(12.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       RelativeDraggingWithoutSelectedAnchorFallsBackToClosestMarker) {
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 1},
      {2.0, 60.0, SQUARE, 0.0, false, 1},
      {6.0, 120.0, SQUARE, 0.0, false, 1},
  };
  COMMAND_T ct = MakeCommand(
      3);  // closest tempo marker relative to anchor, but nothing selected

  fakeCursorTime = 6.0;  // grabs bar 3
  MoveGridToMouse(&ct);
  fakeCursorTime = 12.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(12.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToEditCursorAnchorOnMarkerMovesItsSegments) {
  // Edit cursor is on bar 2, so bar 2 anchors the move and bar 3 is dragged
  // from 6 s to 12 s
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 60.0, SQUARE, 0.0, false, 0},   // bar 2: anchor
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: dragged
  };
  cursor = 2.0;
  COMMAND_T ct =
      MakeCommand(5);  // closest tempo marker relative to edit cursor

  fakeCursorTime = 6.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 12.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(120.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.0, points[1].time, 1e-6);
  EXPECT_NEAR(24.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(12.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToEditCursorCreatesAnchorWithoutMarker) {
  // No marker on the edit cursor at 2 s, so one is created there and bar 2 is
  // dragged from 4 s to 8 s. The new anchor plays at bar 1's tempo and takes
  // the tempo of its segment once it moves
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 2: dragged
  };
  cursor = 2.0;
  COMMAND_T ct = MakeCommand(5);

  fakeCursorTime = 4.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 8.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(2.0, points[1].time, 1e-6);
  EXPECT_NEAR(40.0, points[1].bpm, 1e-6);
  EXPECT_EQ(0, points[1].partial & 2);
  EXPECT_NEAR(8.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToEditCursorBeforeMarkerMovesIt) {
  // Edit cursor is on bar 3, so bar 2 is dragged from 2 s to 3 s, and the
  // segment before it is retempoed to keep bar 1 to bar 2 quarter notes
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 0},  // bar 2: dragged
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 4: anchor on edit cursor
  };
  cursor = 6.0;
  COMMAND_T ct = MakeCommand(5);

  fakeCursorTime = 2.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 3.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(80.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(3.0, points[1].time, 1e-6);
  EXPECT_NEAR(160.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(6.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToEditCursorMovesPointsInBetweenAsGroup) {
  // Bars 2 and 3 are between bar 1 and the anchor on bar 4. Bar 2 is dragged
  // from 2 s to 3 s, bar 3 keeps its quarter note distance to the anchor
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: sets tempo
      {2.0, 120.0, SQUARE, 0.0, false, 0},  // bar 2: dragged
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: moves with bar 2
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 4: anchor on edit cursor
  };
  cursor = 6.0;
  COMMAND_T ct = MakeCommand(5);

  fakeCursorTime = 2.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 3.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(4u, points.size());
  EXPECT_NEAR(80.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(3.0, points[1].time, 1e-6);
  EXPECT_NEAR(160.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(4.5, points[2].time, 1e-6);
  EXPECT_NEAR(160.0, points[2].bpm, 1e-6);
  EXPECT_NEAR(6.0, points[3].time, 1e-6);
  EXPECT_NEAR(120.0, points[3].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToEditCursorCannotCrossAnchor) {
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},
      {2.0, 120.0, SQUARE, 0.0, false, 0},  // dragged
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // anchor on edit cursor
  };
  cursor = 6.0;
  COMMAND_T ct = MakeCommand(5);

  fakeCursorTime = 2.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 7.0;  // past the anchor, so the move is illegal
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(120.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.0, points[1].time, 1e-6);
  EXPECT_NEAR(120.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(6.0, points[2].time, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingTempoMarkerRelativeToTimeSigOnlyAnchorMakesAnchorSetTempo) {
  // Bar 2 is a time signature only marker and the earliest selected marker, so
  // it anchors the move
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},
      {2.0, 60.0, SQUARE, 0.0, true,
       2},  // time signature only anchor (stored bpm ignored)
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // dragged
  };
  COMMAND_T ct = MakeCommand(3);

  fakeCursorTime = 6.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 12.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(2.0, points[1].time, 1e-6);
  EXPECT_NEAR(48.0, points[1].bpm, 1e-6);
  EXPECT_EQ(0, points[1].partial & 2);
  EXPECT_NEAR(12.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest, SelectedFirstTempoMarkerDoesNothingWhenMovedAlone) {
  // The first tempo marker can never move, so a lone selected first marker
  // leaves the map alone
  points = {
      {0.0, 120.0, SQUARE, 0.0, true, 0},   // bar 1: selected, immovable
      {2.0, 120.0, SQUARE, 0.0, false, 0},  // bar 2
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 0.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 1.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(2u, points.size());
  EXPECT_NEAR(0.0, points[0].time, 1e-6);
  EXPECT_NEAR(120.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.0, points[1].time, 1e-6);
  EXPECT_NEAR(120.0, points[1].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest, DraggingSelectedTempoMarkersMovesThemAsGroup) {
  // Bars 2 and 3 are selected and move together from 2 s to 2.5 s, bars 1 and
  // 4 are unselected tempo markers and stay in place
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, true, 0},   // bar 3: moved
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 4: anchor
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime =
      2.0;  // inside the group, which then moves relative to the mouse
  MoveGridToMouse(&ct);
  fakeCursorTime = 2.5;
  MoveGridToMouse(&ct);

  ASSERT_EQ(4u, points.size());
  EXPECT_NEAR(96.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.5, points[1].time, 1e-6);
  EXPECT_NEAR(120.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(4.5, points[2].time, 1e-6);
  EXPECT_NEAR(160.0, points[2].bpm, 1e-6);
  EXPECT_NEAR(6.0, points[3].time, 1e-6);
  EXPECT_NEAR(120.0, points[3].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest, DraggingSelectedTempoMarkersStartsRelativeToMouse) {
  // The mouse is inside the selected group (bars 2 to 3), so the group doesn't
  // jump to it: the first call leaves the map alone and later moves are
  // relative
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, true, 0},   // bar 3: moved
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 4: anchor
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 3.0;
  MoveGridToMouse(&ct);
  ASSERT_EQ(4u, points.size());
  EXPECT_NEAR(2.0, points[1].time, 1e-6);
  EXPECT_NEAR(4.0, points[2].time, 1e-6);

  fakeCursorTime = 3.25;
  MoveGridToMouse(&ct);
  EXPECT_NEAR(2.25, points[1].time, 1e-6);
  EXPECT_NEAR(4.25, points[2].time, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingSelectedTempoMarkersBeforeGroupJumpsEarliest) {
  // The mouse is before the selected group (bars 2 to 3): bar 2 jumps to it and
  // the group keeps its spacing
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, true, 0},   // bar 3: moved
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 4: anchor
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 1.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(4u, points.size());
  EXPECT_NEAR(1.0, points[1].time, 1e-6);
  EXPECT_NEAR(3.0, points[2].time, 1e-6);
}

TEST_F(MoveGridToMouseTest, DraggingSelectedTempoMarkersAfterGroupJumpsLatest) {
  // The mouse is after the selected group (bars 2 to 3): bar 3 jumps to it and
  // bar 2 follows, keeping the group's spacing
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, true, 0},   // bar 3: moved
      {6.0, 120.0, SQUARE, 0.0, false, 0},  // bar 4: anchor
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 5.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(4u, points.size());
  EXPECT_NEAR(3.0, points[1].time, 1e-6);
  EXPECT_NEAR(5.0, points[2].time, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingSelectedTempoMarkersKeepsTimeSigOnlyMarkerInBetween) {
  // Bar 2 is time signature only and unselected, so it keeps its quarter note
  // position after bar 1. Bars 3 and 4 are selected and move 1 s right. Bar 5
  // is an unselected anchor
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, false, 2},  // bar 2: time signature only
      {4.0, 120.0, SQUARE, 0.0, true, 0},   // bar 3: moved
      {6.0, 120.0, SQUARE, 0.0, true, 0},   // bar 4: moved
      {8.0, 120.0, SQUARE, 0.0, false, 0},  // bar 5: anchor
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 4.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 5.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(5u, points.size());
  EXPECT_NEAR(96.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(2.5, points[1].time, 1e-6);
  EXPECT_EQ(2, points[1].partial & 2);
  EXPECT_NEAR(5.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
  EXPECT_NEAR(7.0, points[3].time, 1e-6);
  EXPECT_NEAR(240.0, points[3].bpm, 1e-6);
  EXPECT_NEAR(8.0, points[4].time, 1e-6);
  EXPECT_NEAR(120.0, points[4].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest,
       DraggingSelectedTempoMarkersCannotCrossUnselectedAnchor) {
  // Bar 3 is an unselected anchor between the selected bars 2 and 4. The first
  // move is legal and the second one would push bar 2 past bar 3, so it is
  // ignored
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: anchor
      {6.0, 120.0, SQUARE, 0.0, true, 0},   // bar 4: moved
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 2.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 3.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 5.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(4u, points.size());
  EXPECT_NEAR(80.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(3.0, points[1].time, 1e-6);
  EXPECT_NEAR(240.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(4.0, points[2].time, 1e-6);
  EXPECT_NEAR(80.0, points[2].bpm, 1e-6);
  EXPECT_NEAR(7.0, points[3].time, 1e-6);
  EXPECT_NEAR(120.0, points[3].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest, DraggingSelectedFirstTempoMarkerAnchorsGroup) {
  // The selected first marker is the leftmost anchor, so only bar 2 moves,
  // from 2 s to 3 s, and bar 1 takes the tempo of the new segment
  points = {
      {0.0, 120.0, SQUARE, 0.0, true, 0},   // bar 1: selected, immovable
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, false, 0},  // bar 3: anchor
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 2.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 3.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(0.0, points[0].time, 1e-6);
  EXPECT_NEAR(80.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(3.0, points[1].time, 1e-6);
  EXPECT_NEAR(240.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(4.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

TEST_F(MoveGridToMouseTest, DraggingSelectedTempoMarkersWithoutRightAnchor) {
  // Nothing after the selection is an anchor, so bars 2 and 3 move 1 s right
  // and the last marker keeps its tempo
  points = {
      {0.0, 120.0, SQUARE, 0.0, false, 0},  // bar 1: anchor
      {2.0, 120.0, SQUARE, 0.0, true, 0},   // bar 2: moved
      {4.0, 120.0, SQUARE, 0.0, true, 0},   // bar 3: moved
  };
  COMMAND_T ct = MakeCommand(0);

  fakeCursorTime = 2.0;
  MoveGridToMouse(&ct);
  fakeCursorTime = 3.0;
  MoveGridToMouse(&ct);

  ASSERT_EQ(3u, points.size());
  EXPECT_NEAR(80.0, points[0].bpm, 1e-6);
  EXPECT_NEAR(3.0, points[1].time, 1e-6);
  EXPECT_NEAR(120.0, points[1].bpm, 1e-6);
  EXPECT_NEAR(5.0, points[2].time, 1e-6);
  EXPECT_NEAR(120.0, points[2].bpm, 1e-6);
}

}  // namespace MoveGridToMouse_tests
