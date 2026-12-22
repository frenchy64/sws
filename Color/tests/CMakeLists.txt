# Unit tests for the persistence code in Color.cpp that runs without REAPER.
#
# The REAPER ini-file access used by PersistColors() and UpdateCustomColors() is
# faked by sws_reaper_mock (tests/). The rest of Color.cpp is linked against
# the extension's real sources (sws_extension_static, tests/).

include(GoogleTest)

add_library(sws_color_tests OBJECT
  Color_test.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../Color.cpp
)
target_link_libraries(sws_color_tests PUBLIC sws_reaper_mock GTest::gmock WDL::WDL)
if(TARGET SWELL::swell)
  target_link_libraries(sws_color_tests PUBLIC SWELL::swell)
endif()
set_property(GLOBAL APPEND PROPERTY SWS_UNIT_TEST_OBJECTS sws_color_tests)

add_executable(color_unit_tests
  $<TARGET_OBJECTS:sws_color_tests>
  $<TARGET_OBJECTS:sws_test_shared>
)
target_link_libraries(color_unit_tests PRIVATE sws_reaper_mock sws_test_shared GTest::gmock_main WDL::WDL)
if(TARGET SWELL::swell)
  target_link_libraries(color_unit_tests PRIVATE SWELL::swell)
endif()

gtest_discover_tests(color_unit_tests)
