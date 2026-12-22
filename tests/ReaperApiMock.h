#pragma once

#include <gmock/gmock.h>

#include "stdafx.h"

// X-macro listing every mocked REAPER function as X(return, name, (params)).
// Used to declare the gmock methods here and to wire up the REAPER function
// pointers in ReaperApiMock.cpp.
#define REAPER_API_MOCK_FUNCTIONS(X)                                          \
  X(int, CountTracks, (ReaProject*))                                          \
  X(MediaTrack*, GetTrack, (ReaProject*, int))                                \
  X(MediaTrack*, GetMasterTrack, (ReaProject*))                               \
  X(MediaTrack*, CSurf_TrackFromID, (int, bool))                              \
  X(int, CSurf_TrackToID, (MediaTrack*, bool))                                \
  X(TrackEnvelope*, GetTrackEnvelope, (MediaTrack*, int))                     \
  X(TrackEnvelope*, GetTrackEnvelopeByName, (MediaTrack*, const char*))       \
  X(int, CountTrackEnvelopes, (MediaTrack*))                                  \
  X(double, GetMediaTrackInfo_Value, (MediaTrack*, const char*))              \
  X(int, GetTrackNumSends, (MediaTrack*, int))                                \
  X(void*, GetSetTrackSendInfo, (MediaTrack*, int, int, const char*, void*))  \
  X(double, GetTrackSendInfo_Value, (MediaTrack*, int, int, const char*))     \
  X(int, GetGlobalAutomationOverride, ())                                     \
  X(double, GetEnvelopeInfo_Value, (TrackEnvelope*, const char*))             \
  X(bool, GetEnvelopeName, (TrackEnvelope*, char*, int))                      \
  X(bool, GetSetEnvelopeState, (TrackEnvelope*, char*, int))                  \
  X(int, CountMediaItems, (ReaProject*))                                      \
  X(MediaItem*, GetMediaItem, (ReaProject*, int))                             \
  X(int, CountTakes, (MediaItem*))                                            \
  X(MediaItem_Take*, GetTake, (MediaItem*, int))                              \
  X(MediaItem_Take*, GetMediaItemTake, (MediaItem*, int))                     \
  X(PCM_source*, GetMediaItemTake_Source, (MediaItem_Take*))                  \
  X(double, GetMediaItemTakeInfo_Value, (MediaItem_Take*, const char*))       \
  X(int, SetTakeStretchMarker, (MediaItem_Take*, int, double, const double*)) \
  X(int, CountTakeEnvelopes, (MediaItem_Take*))                               \
  X(TrackEnvelope*, GetTakeEnvelope, (MediaItem_Take*, int))                  \
  X(TrackEnvelope*, GetTakeEnvelopeByName, (MediaItem_Take*, const char*))    \
  X(int, CountTempoTimeSigMarkers, (ReaProject*))                             \
  X(bool, GetTempoTimeSigMarker,                                              \
    (ReaProject*, int, double*, int*, double*, double*, int*, int*, bool*))   \
  X(void, TimeMap_GetTimeSigAtTime,                                           \
    (ReaProject*, double, int*, int*, double*))                               \
  X(bool, SetTempoTimeSigMarker,                                              \
    (ReaProject*, int, double, int, double, double, int, int, bool))          \
  X(double, TimeMap_timeToQN, (double))                                       \
  X(void, GetProjectTimeSignature2, (ReaProject*, double*, double*))          \
  X(int, CountEnvelopePoints, (TrackEnvelope*))                               \
  X(bool, GetEnvelopePoint,                                                   \
    (TrackEnvelope*, int, double*, double*, int*, double*, bool*))            \
  X(bool, SetEnvelopePoint,                                                   \
    (TrackEnvelope*, int, double*, double*, int*, double*, bool*, bool*))     \
  X(bool, InsertEnvelopePoint,                                                \
    (TrackEnvelope*, double, double, int, double, bool, bool*))               \
  X(bool, DeleteEnvelopePointRange, (TrackEnvelope*, double, double))         \
  X(bool, Envelope_SortPoints, (TrackEnvelope*))                              \
  X(int, GetEnvelopeScalingMode, (TrackEnvelope*))                            \
  X(char*, GetSetObjectState, (void*, const char*))                           \
  X(void, FreeHeapPtr, (void*))                                               \
  X(void, PreventUIRefresh, (int))                                            \
  X(void, UpdateArrange, ())                                                  \
  X(void, UpdateTimeline, ())                                                 \
  X(void*, get_config_var, (const char*, int*))                               \
  X(int, projectconfig_var_getoffs, (const char*, int*))                      \
  X(void*, projectconfig_var_addr, (ReaProject*, int))                        \
  X(const char*, get_ini_file, ())                                            \
  X(int, CountSelectedMediaItems, (ReaProject*))                              \
  X(MediaItem*, GetSelectedMediaItem, (ReaProject*, int))                     \
  X(double, GetMediaItemInfo_Value, (MediaItem*, const char*))                \
  X(bool, SetMediaItemInfo_Value, (MediaItem*, const char*, double))          \
  X(double, GetCursorPositionEx, (ReaProject*))                               \
  X(double, GetPlayPositionEx, (ReaProject*))                                 \
  X(int, GetPlayStateEx, (ReaProject*))                                       \
  X(int, plugin_register, (const char*, void*))                               \
  X(double, GetHZoomLevel, ())                                                \
  X(void, SetEditCurPos2, (ReaProject*, double, bool, bool))                  \
  X(void, Undo_BeginBlock2, (ReaProject*))                                    \
  X(void, Undo_EndBlock2, (ReaProject*, const char*, int))                    \
  X(void, Undo_OnStateChangeEx2, (ReaProject*, const char*, int, int))        \
  X(double, TimeMap_timeToQN_abs, (ReaProject*, double))                      \
  X(double, TimeMap_QNToTime_abs, (ReaProject*, double))                      \
  X(double, TimeMap2_timeToBeats,                                             \
    (ReaProject*, double, int*, int*, double*, int*))                         \
  X(double, TimeMap2_beatsToTime, (ReaProject*, double, const int*))          \
  X(double, SnapToGrid, (ReaProject*, double))                                \
  X(double, TimeMap_QNToTime, (double))                                       \
  X(int, GetNumTracks, ())                                                    \
  X(MediaItem*, GetTrackMediaItem, (MediaTrack*, int))                        \
  X(int, GetTrackNumMediaItems, (MediaTrack*))                                \
  X(int, NamedCommandLookup, (const char*))

#define REAPER_API_MOCK_DECLARE_METHOD(ret, name, args) \
  MOCK_METHOD(ret, name, args);

// gmock stand-in for the REAPER API functions reached by the code under test.
// Install() points the REAPER function pointers at this object and Uninstall()
// clears them again. Use testing::NiceMock to ignore uninteresting calls.
class ReaperApiMock {
 public:
  static void Install(ReaperApiMock& mock);
  static void Uninstall();

  REAPER_API_MOCK_FUNCTIONS(REAPER_API_MOCK_DECLARE_METHOD)
};
