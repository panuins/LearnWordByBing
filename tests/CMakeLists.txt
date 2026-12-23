function(test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE core GTest::gtest_main json)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

test(test_util)
test(test_parser)
test(test_database)
test(test_render)
test(test_cache)
test(test_scheduler)

# 保持率策略单独编译一份，验证编译期切换；只链接调度器与 util，避免符号冲突。
add_executable(test_scheduler_retention test_scheduler.cpp)
target_link_libraries(test_scheduler_retention PRIVATE scheduler_retention GTest::gtest_main)
add_test(NAME test_scheduler_retention COMMAND test_scheduler_retention)

foreach(target test_parser test_cache)
  target_compile_definitions(${target} PRIVATE
    SAMPLES_DIR="${CMAKE_SOURCE_DIR}/samples")
endforeach()
