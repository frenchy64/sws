# Unit tests for cfillion code that runs without REAPER.
#
# REAPER API functions are replaced by the gmock fakes in sws_reaper_mock (tests/).
# The extension's real sources are linked from sws_extension_static (tests/).

include(GoogleTest)

add_library(sws_cfillion_tests OBJECT
  cfillion_test.cpp
  preview_test.cpp
  tempomarkerduplicator_test.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../preview.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../tempomarkerduplicator.cpp
)
target_link_libraries(sws_cfillion_tests PUBLIC sws_reaper_mock GTest::gmock WDL::WDL)
set_property(GLOBAL APPEND PROPERTY SWS_UNIT_TEST_OBJECTS sws_cfillion_tests)

add_executable(cfillion_unit_tests
  $<TARGET_OBJECTS:sws_cfillion_tests>
)
target_link_libraries(cfillion_unit_tests PRIVATE sws_reaper_mock sws_extension_static GTest::gmock_main WDL::WDL)

gtest_discover_tests(cfillion_unit_tests)
