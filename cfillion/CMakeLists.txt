target_sources(sws
PRIVATE
  cfillion.cpp
  pitchshiftsource.cpp
  preview.cpp
  tempomarkerduplicator.cpp
)

if(SWS_BUILD_TESTS)
  add_subdirectory(tests)
endif()
