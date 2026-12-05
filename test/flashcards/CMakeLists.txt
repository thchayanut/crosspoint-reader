add_executable(FlashcardsTest FlashcardsTest.cpp ${REPO_ROOT}/lib/Flashcards/Flashcards.cpp)
target_link_libraries(FlashcardsTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(FlashcardsTest PRIVATE ${REPO_ROOT}/lib/Flashcards)
gtest_discover_tests(FlashcardsTest TEST_PREFIX "FlashcardsTest.")
