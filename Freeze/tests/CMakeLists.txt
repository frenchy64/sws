# Unit tests for ActiveTake.cpp, which runs without REAPER.
#
# REAPER API functions are faked by sws_reaper_mock (tests/). ActiveTake.cpp is
# compiled into the test objects; the rest of the extension's helpers (GUID and
# SWS utilities) come from sws_extension_static (tests/), as in Breeder and Color.

include(GoogleTest)

add_library(sws_freeze_tests OBJECT
  ActiveTake_test.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../ActiveTake.cpp
)
target_link_libraries(sws_freeze_tests PUBLIC sws_reaper_mock GTest::gmock WDL::WDL)
set_property(GLOBAL APPEND PROPERTY SWS_UNIT_TEST_OBJECTS sws_freeze_tests)

add_executable(freeze_unit_tests
  $<TARGET_OBJECTS:sws_freeze_tests>
  $<TARGET_OBJECTS:sws_test_shared>
)
target_link_libraries(freeze_unit_tests PRIVATE sws_reaper_mock sws_test_shared sws_extension_static GTest::gmock_main WDL::WDL)

gtest_discover_tests(freeze_unit_tests)
