add_executable(test_his_store test_his_store.cpp)
target_link_libraries(test_his_store PRIVATE filescope_his filescope_test_support)
filescope_configure_target(test_his_store)
filescope_add_test(test_his_store test_his_store)
set_tests_properties(test_his_store PROPERTIES LABELS unit)

if(FILESCOPE_SANITIZER STREQUAL "thread")
  set(snapshot_benchmark_launcher ${SETARCH_EXECUTABLE} ${CMAKE_SYSTEM_PROCESSOR} -R)
endif()
add_test(NAME test_his_bench_snapshot
         COMMAND ${snapshot_benchmark_launcher} $<TARGET_FILE:test_his_store> -m perf -p /his/snapshot/benchmark)
set_tests_properties(test_his_bench_snapshot PROPERTIES LABELS benchmark)
