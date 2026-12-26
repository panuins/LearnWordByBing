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

foreach(target test_parser test_cache)
  target_compile_definitions(${target} PRIVATE
    SAMPLES_DIR="${CMAKE_SOURCE_DIR}/samples")
endforeach()
