# Unit tests for Breeder code that runs without REAPER.
#
# REAPER API functions are replaced by gmock fakes (ReaperApiMock.cpp) and the
# SWS helpers that BR_EnvelopeUtil.cpp needs are stubbed (SwsStubs.cpp). Only
# reaper/reaper.cpp, which defines the REAPER function pointers, is compiled as-is.

include(GoogleTest)

find_package(GTest CONFIG QUIET)
if(NOT TARGET GTest::gmock_main)
  include(FetchContent)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.18.0
    GIT_SHALLOW    TRUE
  )
  FetchContent_MakeAvailable(googletest)
endif()

add_executable(br_envelope_tests
  BR_EnvelopeCommit_test.cpp
  ReaperApiMock.cpp
  SwsStubs.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_EnvelopeUtil.cpp
  ${PROJECT_SOURCE_DIR}/reaper/reaper.cpp
)

target_compile_features(br_envelope_tests PRIVATE cxx_std_14) # GoogleMock requires C++14

# Same headers and defines as the sws target, so the code under test compiles identically
target_include_directories(br_envelope_tests PRIVATE $<TARGET_PROPERTY:sws,INCLUDE_DIRECTORIES>)
target_compile_definitions(br_envelope_tests PRIVATE $<TARGET_PROPERTY:sws,COMPILE_DEFINITIONS>)

target_link_libraries(br_envelope_tests PRIVATE GTest::gmock_main WDL::WDL)

gtest_discover_tests(br_envelope_tests)
