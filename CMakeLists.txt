cmake_minimum_required(VERSION 3.22)
project(learnWordsByBing VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 遗忘曲线策略：仅允许编译期选择，界面不暴露任何运行时开关
set(STRATEGY "STEPS" CACHE STRING "艾滨浩斯策略：STEPS 或 RETENTION")
set_property(CACHE STRATEGY PROPERTY STRINGS STEPS RETENTION)
if(NOT STRATEGY STREQUAL "STEPS" AND NOT STRATEGY STREQUAL "RETENTION")
  message(FATAL_ERROR "STRATEGY 必须是 STEPS 或 RETENTION，当前为 ${STRATEGY}")
endif()

option(BUILD_TESTS "构建 core 测试" ON)
option(BUILD_DESKTOP "构建 Qt Widgets 桌面端" ON)

add_subdirectory(third_party)
add_subdirectory(src/core)

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(BUILD_DESKTOP)
  # 桌面 UI 骨架在 Qt WebEngine 模块补齐后启用
  add_subdirectory(src/desktop)
endif()

add_custom_target(project_ai_coding_description SOURCES
  AGENTS.md
  docs/design.md
)

add_custom_target(samples SOURCES
  samples/go.html
  samples/jade.html
  samples/potato.html
  samples/potatoes.html
  samples/lofty.html
  samples/combination.html
  samples/jade_har.json
)
