target_sources(sws
PRIVATE
  ActiveTake.cpp
  Freeze.cpp
  ItemSelState.cpp
  MuteState.cpp
  TimeState.cpp
  TrackItemState.cpp
)

if(SWS_BUILD_TESTS)
  add_subdirectory(tests)
endif()
