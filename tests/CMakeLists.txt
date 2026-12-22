# Unit test support and the executable that runs every suite in one process.
#
# sws_reaper_mock provides gmock fakes for the REAPER API (ReaperApiMock.h). It
# also compiles reaper/reaper.cpp, which defines the REAPER function pointers that
# the fakes are installed into.
#
# Each test subdirectory defines an object library holding its suite and an
# executable for that suite alone (e.g. breeder_unit_tests). sws_unit_tests links
# every suite. Object libraries are used instead of static libraries because a
# static library only links the objects something references, which would drop
# the self-registering tests.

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

add_library(sws_reaper_mock STATIC
  ReaperApiMock.cpp
  ${PROJECT_SOURCE_DIR}/reaper/reaper.cpp
)

target_compile_features(sws_reaper_mock PUBLIC cxx_std_14) # GoogleMock requires C++14

# Same headers and defines as the sws target, so the code under test compiles identically
target_include_directories(sws_reaper_mock PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  $<TARGET_PROPERTY:sws,INCLUDE_DIRECTORIES>
)
target_compile_definitions(sws_reaper_mock PUBLIC $<TARGET_PROPERTY:sws,COMPILE_DEFINITIONS>)

target_link_libraries(sws_reaper_mock PUBLIC GTest::gmock WDL::WDL)

add_library(sws_test_shared OBJECT SharedStubs.cpp)
target_link_libraries(sws_test_shared PUBLIC sws_reaper_mock)
set_property(GLOBAL APPEND PROPERTY SWS_UNIT_TEST_OBJECTS sws_test_shared)

get_property(SWS_UNIT_TEST_OBJECTS GLOBAL PROPERTY SWS_UNIT_TEST_OBJECTS)
set(sws_unit_test_objects)
foreach(lib IN LISTS SWS_UNIT_TEST_OBJECTS)
  list(APPEND sws_unit_test_objects $<TARGET_OBJECTS:${lib}>)
endforeach()

add_executable(sws_unit_tests ${sws_unit_test_objects})

target_link_libraries(sws_unit_tests PRIVATE ${SWS_UNIT_TEST_OBJECTS} sws_reaper_mock GTest::gmock_main WDL::WDL JNetLib::JNetLib)
if(TARGET SWELL::swell)
  target_link_libraries(sws_unit_tests PRIVATE SWELL::swell)
endif()
