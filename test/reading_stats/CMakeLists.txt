# Reading stats engine (planning/reading-stats.md, Phase 1). Uses arduinojson_src (declared in ../ai_settings).
FetchContent_GetProperties(arduinojson_src)

add_executable(ReadingStatsTest
  ReadingStatsTest.cpp
  ${REPO_ROOT}/src/stats/ReadingStats.cpp
)
target_include_directories(ReadingStatsTest PRIVATE
  ${arduinojson_src_SOURCE_DIR}/src
  ${REPO_ROOT}/src
)
target_link_libraries(ReadingStatsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadingStatsTest)

add_executable(ReadingStatsDump
  ReadingStatsDump.cpp
  ${REPO_ROOT}/src/stats/ReadingStats.cpp
)
target_include_directories(ReadingStatsDump PRIVATE
  ${arduinojson_src_SOURCE_DIR}/src
  ${REPO_ROOT}/src
)
target_link_libraries(ReadingStatsDump PRIVATE crosspoint_test_common)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME ReadingStatsMatchesReference
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/compare_with_reference.py
          $<TARGET_FILE:ReadingStatsDump> ${REPO_ROOT}/scripts/reading_stats_ref.py
          ${CMAKE_CURRENT_BINARY_DIR}/ref_cases
)
