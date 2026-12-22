target_sources(sws
PRIVATE
  Autocolor.cpp
  Color.cpp
)

if(SWS_BUILD_TESTS)
  add_subdirectory(tests)
endif()
