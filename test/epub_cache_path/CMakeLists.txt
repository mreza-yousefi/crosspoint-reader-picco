add_executable(EpubCachePathTest
  EpubCachePathTest.cpp
)

target_include_directories(EpubCachePathTest PRIVATE
  ${REPO_ROOT}/lib/Epub
)

target_link_libraries(EpubCachePathTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(EpubCachePathTest)
