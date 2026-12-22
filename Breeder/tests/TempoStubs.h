#pragma once

#include <vector>

// Test controls for the SWS helpers that BR_Tempo.cpp calls. The grid helpers
// use a fixed 1 s grid with 4 s measures, so tests can predict grid lines.
void ResetTempoStubs();

void SetIsPlaying(bool playing);
// Time returned by PositionAtMouseCursor(), negative when there is no mouse
// position
void SetMouseTime(double time);
void SetTempoShapeOptions(bool split, double splitRatio);

// ctor-supplied COMMAND_T::user values, in registration order
std::vector<int> RegisteredContinuousActionIds();
// Positions passed to InsertStretchMarker(s)InAllItems()
const std::vector<double>& StretchMarkersInserted();
