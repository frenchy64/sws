# Unit tests for Breeder code that runs without REAPER.
#
# REAPER API functions are replaced by the gmock fakes in sws_reaper_mock (tests/)
# and the SWS helpers that BR_EnvelopeUtil.cpp needs are stubbed (SwsStubs.cpp).

include(GoogleTest)

add_library(sws_breeder_tests OBJECT
  BR_EnvelopeCommit_test.cpp
  BR_EnvelopeUtil_AverageProjTempo_test.cpp
  BR_EnvelopeUtil_CalculateMeasureAtPosition_test.cpp
  BR_EnvelopeUtil_CalculateMiddlePoint_test.cpp
  BR_EnvelopeUtil_CalculatePositionAtMeasure_test.cpp
  BR_EnvelopeUtil_CalculateSplitMiddlePoints_test.cpp
  BR_EnvelopeUtil_CalculateTempoAtPosition_test.cpp
  BR_EnvelopeUtil_ConstructReceiveEnv_test.cpp
  BR_EnvelopeUtil_CountTrackEnvelopePanels_test.cpp
  BR_EnvelopeUtil_EnvVis_test.cpp
  BR_EnvelopeUtil_FindClosestTempoMarker_test.cpp
  BR_EnvelopeUtil_FindNextTempoMarker_test.cpp
  BR_EnvelopeUtil_FindPreviousTempoMarker_test.cpp
  BR_EnvelopeUtil_FindTempoMarker_test.cpp
  BR_EnvelopeUtil_GetDefaultPointShape_test.cpp
  BR_EnvelopeUtil_GetEffectiveAutomationMode_test.cpp
  BR_EnvelopeUtil_GetEnvId_test.cpp
  BR_EnvelopeUtil_GetEnvParent_test.cpp
  BR_EnvelopeUtil_GetEnvType_test.cpp
  BR_EnvelopeUtil_GetProjectSettingsTempo_test.cpp
  BR_EnvelopeUtil_GetSelPoints_test.cpp
  BR_EnvelopeUtil_GetSendEnvEffectiveAutomationMode_test.cpp
  BR_EnvelopeUtil_GetTakeEnv_test.cpp
  BR_EnvelopeUtil_GetTakeEnvParent_test.cpp
  BR_EnvelopeUtil_GetTempoEnv_test.cpp
  BR_EnvelopeUtil_GetVolEnv_test.cpp
  BR_EnvelopeUtil_GetVolEnvPreFX_test.cpp
  BR_EnvelopeUtil_InitTempoMap_test.cpp
  BR_EnvelopeUtil_RemoveTempoMap_test.cpp
  BR_EnvelopeUtil_ShowSendEnvelopes_test.cpp
  BR_EnvelopeUtil_ToggleShowSendEnvelope_test.cpp
  BR_EnvelopeUtil_UnselectAllTempoMarkers_test.cpp
  BR_EnvelopeUtil_UpdateTempoTimeline_test.cpp
  SwsStubs.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../BR_EnvelopeUtil.cpp
)
target_link_libraries(sws_breeder_tests PUBLIC sws_reaper_mock GTest::gmock WDL::WDL)
set_property(GLOBAL APPEND PROPERTY SWS_UNIT_TEST_OBJECTS sws_breeder_tests)

add_executable(breeder_unit_tests
  $<TARGET_OBJECTS:sws_breeder_tests>
  $<TARGET_OBJECTS:sws_test_shared>
)
target_link_libraries(breeder_unit_tests PRIVATE sws_reaper_mock sws_test_shared GTest::gmock_main WDL::WDL)

gtest_discover_tests(breeder_unit_tests)
