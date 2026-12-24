# Unit tests for Breeder code that runs without REAPER.
#
# REAPER API functions are replaced by the gmock fakes in sws_reaper_mock (tests/).
# The extension's real sources are linked from sws_extension_static (tests/).

include(GoogleTest)

add_library(sws_breeder_tests OBJECT
  BR_ContinuousActions_test.cpp
  BR_Envelope_test.cpp
  BR_EnvelopeUtil_test.cpp
  BR_Loudness_test.cpp
  BR_MidiEditor_test.cpp
  BR_MidiUtil_test.cpp
  BR_Misc_test.cpp
  BR_MouseUtil_test.cpp
  BR_Tempo_test.cpp
  BR_TempoDlg_test.cpp
  BR_Timer_test.cpp
  BR_Update_test.cpp
  BR_test.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_ContinuousActions.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_Envelope.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_EnvelopeUtil.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_MidiEditor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_MouseUtil.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_Tempo.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_TempoDlg.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_Timer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_Update.cpp
)
target_link_libraries(sws_breeder_tests PUBLIC sws_reaper_mock GTest::gmock WDL::WDL JNetLib::JNetLib)
set_property(GLOBAL APPEND PROPERTY SWS_UNIT_TEST_OBJECTS sws_breeder_tests)

add_executable(breeder_unit_tests
  $<TARGET_OBJECTS:sws_breeder_tests>
  $<TARGET_OBJECTS:sws_test_shared>
)
target_link_libraries(breeder_unit_tests PRIVATE sws_reaper_mock sws_test_shared sws_extension_static GTest::gmock_main WDL::WDL JNetLib::JNetLib)

gtest_discover_tests(breeder_unit_tests)
