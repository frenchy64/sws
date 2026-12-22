// Stand-ins for the SWS helpers that BR_Tempo.cpp calls. The real definitions
// live in the continuous action, mouse, dialog and grid sources, which need the
// full extension and cannot be linked into a standalone test.

#include "TempoStubs.h"

// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include <cmath>
#include <vector>

#include "Breeder/BR_ContinuousActions.h"
#include "Breeder/BR_MidiUtil.h"
#include "Breeder/BR_MouseUtil.h"
#include "Breeder/BR_TempoDlg.h"
#include "Breeder/BR_Util.h"
#include "WDL/localize/localize.h"
#include "sws_util.h"

namespace {

std::vector<BR_ContinuousAction*> g_continuousActions;
std::vector<double> g_stretchMarkers;
bool g_isPlaying = false;
double g_mouseTime = -1;
bool g_tempoShapeSplit = false;
double g_tempoShapeSplitRatio = 0.5;

}  // namespace

void ResetTempoStubs() {
  for (BR_ContinuousAction* action : g_continuousActions) delete action;
  g_continuousActions.clear();
  g_stretchMarkers.clear();
  g_isPlaying = false;
  g_mouseTime = -1;
  g_tempoShapeSplit = false;
  g_tempoShapeSplitRatio = 0.5;
}

void SetIsPlaying(bool playing) { g_isPlaying = playing; }
void SetMouseTime(double time) { g_mouseTime = time; }
void SetTempoShapeOptions(bool split, double splitRatio) {
  g_tempoShapeSplit = split;
  g_tempoShapeSplitRatio = splitRatio;
}

std::vector<int> RegisteredContinuousActionIds() {
  std::vector<int> ids;
  for (const BR_ContinuousAction* action : g_continuousActions)
    ids.push_back(static_cast<int>(action->ct->user));
  return ids;
}

const std::vector<double>& StretchMarkersInserted() { return g_stretchMarkers; }

BR_ContinuousAction::BR_ContinuousAction(
    COMMAND_T* ct, bool (*init)(COMMAND_T*, bool), int (*doUndo)(COMMAND_T*),
    HCURSOR (*setMouse)(COMMAND_T*, int),
    WDL_FastString (*setTooltip)(COMMAND_T*, int, bool*, RECT*))
    : Init(init),
      DoUndo(doUndo),
      SetMouse(setMouse),
      SetTooltip(setTooltip),
      ct(ct) {}

bool ContinuousActionRegister(BR_ContinuousAction* action) {
  g_continuousActions.push_back(action);
  return true;
}

void ContinuousActionStopAll() {}

BR_MidiItemTimePos::BR_MidiItemTimePos(MediaItem*) {}

void BR_MidiItemTimePos::Restore(double) {}

// Grid lines are whole seconds, measures are every 4 s
double GetClosestGridLine(double position) { return std::round(position); }

double GetClosestLeftSideGridLine(double position) {
  return std::floor(position);
}

double GetClosestRightSideGridLine(double position) {
  return std::ceil(position);
}

double GetClosestMeasureGridLine(double position) {
  return std::round(position / 4) * 4;
}

double GetNextGridDiv(double position) { return std::floor(position) + 1; }

double GetPrevGridDiv(double position) { return std::ceil(position) - 1; }

int GetFirstDigit(int val) {
  val = std::abs(val);
  while (val >= 10) val /= 10;
  return val;
}

const char* GetLocalizedActionName(const char* defaultStr, int, const char*) {
  return defaultStr;
}

int IsSwsAction(const char*) { return 0; }

HCURSOR GetSwsMouseCursor(BR_MouseCursor) { return nullptr; }

bool GetTempoShapeOptions(double* splitRatio) {
  if (splitRatio) *splitRatio = g_tempoShapeSplitRatio;
  return g_tempoShapeSplit;
}

bool InsertStretchMarkerInAllItems(double position, bool, double, bool) {
  g_stretchMarkers.push_back(position);
  return true;
}

bool InsertStretchMarkersInAllItems(const std::vector<double>& stretchMarkers,
                                    bool, double, bool) {
  g_stretchMarkers.insert(g_stretchMarkers.end(), stretchMarkers.begin(),
                          stretchMarkers.end());
  return !stretchMarkers.empty();
}

bool IsPlaying(ReaProject*) { return g_isPlaying; }

double PositionAtMouseCursor(bool, bool, int*, bool*) { return g_mouseTime; }

WDL_DLGRET ConvertMarkersToTempoProc(HWND, UINT, WPARAM, LPARAM) { return 0; }

WDL_DLGRET SelectAdjustTempoProc(HWND, UINT, WPARAM, LPARAM) { return 0; }

WDL_DLGRET RandomizeTempoProc(HWND, UINT, WPARAM, LPARAM) { return 0; }

WDL_DLGRET TempoShapeOptionsProc(HWND, UINT, WPARAM, LPARAM) { return 0; }
