#pragma once

#include <gmock/gmock.h>

#include "stdafx.h"

// gmock stand-in for the REAPER API functions reached by the code under test.
// Install() points the REAPER function pointers at this object and Uninstall()
// clears them again. Use testing::NiceMock to ignore uninteresting calls.
class ReaperApiMock {
 public:
  static void Install(ReaperApiMock& mock);
  static void Uninstall();

  MOCK_METHOD(int, CountTracks, (ReaProject*));
  MOCK_METHOD(MediaTrack*, GetTrack, (ReaProject*, int));
  MOCK_METHOD(MediaTrack*, GetMasterTrack, (ReaProject*));
  MOCK_METHOD(MediaTrack*, CSurf_TrackFromID, (int, bool));
  MOCK_METHOD(int, CSurf_TrackToID, (MediaTrack*, bool));
  MOCK_METHOD(TrackEnvelope*, GetTrackEnvelope, (MediaTrack*, int));
  MOCK_METHOD(TrackEnvelope*, GetTrackEnvelopeByName,
              (MediaTrack*, const char*));
  MOCK_METHOD(int, CountTrackEnvelopes, (MediaTrack*));
  MOCK_METHOD(double, GetMediaTrackInfo_Value, (MediaTrack*, const char*));
  MOCK_METHOD(int, GetTrackNumSends, (MediaTrack*, int));
  MOCK_METHOD(void*, GetSetTrackSendInfo,
              (MediaTrack*, int, int, const char*, void*));
  MOCK_METHOD(double, GetTrackSendInfo_Value,
              (MediaTrack*, int, int, const char*));
  MOCK_METHOD(int, GetGlobalAutomationOverride, ());

  MOCK_METHOD(double, GetEnvelopeInfo_Value, (TrackEnvelope*, const char*));
  MOCK_METHOD(bool, GetEnvelopeName, (TrackEnvelope*, char*, int));
  MOCK_METHOD(bool, GetSetEnvelopeState, (TrackEnvelope*, char*, int));

  MOCK_METHOD(int, CountMediaItems, (ReaProject*));
  MOCK_METHOD(MediaItem*, GetMediaItem, (ReaProject*, int));
  MOCK_METHOD(int, CountTakes, (MediaItem*));
  MOCK_METHOD(MediaItem_Take*, GetTake, (MediaItem*, int));
  MOCK_METHOD(int, CountTakeEnvelopes, (MediaItem_Take*));
  MOCK_METHOD(TrackEnvelope*, GetTakeEnvelope, (MediaItem_Take*, int));
  MOCK_METHOD(TrackEnvelope*, GetTakeEnvelopeByName,
              (MediaItem_Take*, const char*));
  MOCK_METHOD(int, CountTempoTimeSigMarkers, (ReaProject*));
  MOCK_METHOD(bool, GetTempoTimeSigMarker,
              (ReaProject*, int, double*, int*, double*, double*, int*, int*,
               bool*));
  MOCK_METHOD(void, TimeMap_GetTimeSigAtTime,
              (ReaProject*, double, int*, int*, double*));
  MOCK_METHOD(bool, SetTempoTimeSigMarker,
              (ReaProject*, int, double, int, double, double, int, int, bool));
  MOCK_METHOD(double, TimeMap_timeToQN, (double));
  MOCK_METHOD(void, GetProjectTimeSignature2, (ReaProject*, double*, double*));

  MOCK_METHOD(int, CountEnvelopePoints, (TrackEnvelope*));
  MOCK_METHOD(bool, GetEnvelopePoint,
              (TrackEnvelope*, int, double*, double*, int*, double*, bool*));
  MOCK_METHOD(bool, SetEnvelopePoint,
              (TrackEnvelope*, int, double*, double*, int*, double*, bool*,
               bool*));
  MOCK_METHOD(bool, InsertEnvelopePoint,
              (TrackEnvelope*, double, double, int, double, bool, bool*));
  MOCK_METHOD(bool, DeleteEnvelopePointRange, (TrackEnvelope*, double, double));
  MOCK_METHOD(bool, Envelope_SortPoints, (TrackEnvelope*));
  MOCK_METHOD(int, GetEnvelopeScalingMode, (TrackEnvelope*));
  MOCK_METHOD(char*, GetSetObjectState, (void*, const char*));
  MOCK_METHOD(void, FreeHeapPtr, (void*));

  MOCK_METHOD(void, PreventUIRefresh, (int));
  MOCK_METHOD(void, UpdateArrange, ());
  MOCK_METHOD(void, UpdateTimeline, ());

  MOCK_METHOD(void*, get_config_var, (const char*, int*));
  MOCK_METHOD(int, projectconfig_var_getoffs, (const char*, int*));
  MOCK_METHOD(void*, projectconfig_var_addr, (ReaProject*, int));

  MOCK_METHOD(const char*, get_ini_file, ());

  MOCK_METHOD(int, CountSelectedMediaItems, (ReaProject*));
  MOCK_METHOD(MediaItem*, GetSelectedMediaItem, (ReaProject*, int));
  MOCK_METHOD(double, GetMediaItemInfo_Value, (MediaItem*, const char*));
  MOCK_METHOD(bool, SetMediaItemInfo_Value, (MediaItem*, const char*, double));
  MOCK_METHOD(double, GetCursorPositionEx, (ReaProject*));
  MOCK_METHOD(double, GetPlayPositionEx, (ReaProject*));
  MOCK_METHOD(double, GetHZoomLevel, ());
  MOCK_METHOD(void, SetEditCurPos2, (ReaProject*, double, bool, bool));
  MOCK_METHOD(void, Undo_BeginBlock2, (ReaProject*));
  MOCK_METHOD(void, Undo_EndBlock2, (ReaProject*, const char*, int));
  MOCK_METHOD(void, Undo_OnStateChangeEx2,
              (ReaProject*, const char*, int, int));
  MOCK_METHOD(double, TimeMap_timeToQN_abs, (ReaProject*, double));
  MOCK_METHOD(double, TimeMap_QNToTime_abs, (ReaProject*, double));
  MOCK_METHOD(double, TimeMap2_timeToBeats,
              (ReaProject*, double, int*, int*, double*, int*));
  MOCK_METHOD(int, NamedCommandLookup, (const char*));
};
