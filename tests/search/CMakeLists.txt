add_executable(test_search test_search.cpp)
target_link_libraries(test_search PRIVATE filescope_search filescope_test_support)
filescope_configure_target(test_search)
filescope_add_test(search test_search)
set_tests_properties(search PROPERTIES LABELS unit)

add_executable(test_search_index test_index.cpp)
target_link_libraries(test_search_index PRIVATE filescope_search filescope_mon filescope_test_support
                      PkgConfig::SQLITE3)
filescope_configure_target(test_search_index)
filescope_add_test(search_index test_search_index)
set_tests_properties(search_index PROPERTIES LABELS "integration;stress")
