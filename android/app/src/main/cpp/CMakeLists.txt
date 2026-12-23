cmake_minimum_required(VERSION 3.22)
project(jni LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# 所有静态库最终都要链入 .so，统一生成位置无关代码。
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# app/src/main/cpp -> 仓库根目录
get_filename_component(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

set(STRATEGY "STEPS" CACHE STRING "艾滨浩斯策略：STEPS 或 RETENTION")
if(NOT STRATEGY STREQUAL "STEPS" AND NOT STRATEGY STREQUAL "RETENTION")
  message(FATAL_ERROR "STRATEGY 必须是 STEPS 或 RETENTION")
endif()

# 第三方依赖与桌面端共用同一份 vendored 源码，版本见 third_party/*/VERSION。
add_library(sqlite3 STATIC ${PROJECT_ROOT}/third_party/sqlite/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${PROJECT_ROOT}/third_party/sqlite/include)
target_compile_definitions(sqlite3 PRIVATE SQLITE_THREADSAFE=1 SQLITE_ENABLE_COLUMN_METADATA)

file(GLOB GUMBO_SOURCES ${PROJECT_ROOT}/third_party/gumbo/src/*.c)
add_library(gumbo STATIC ${GUMBO_SOURCES})
target_include_directories(gumbo PUBLIC ${PROJECT_ROOT}/third_party/gumbo/src)

add_library(json INTERFACE)
target_include_directories(json INTERFACE ${PROJECT_ROOT}/third_party/json/include)

add_library(util STATIC ${PROJECT_ROOT}/src/core/src/util.cpp)
target_include_directories(util PUBLIC ${PROJECT_ROOT}/src/core/include)

add_library(scheduler STATIC ${PROJECT_ROOT}/src/core/src/scheduler/review_scheduler.cpp)
target_include_directories(scheduler PUBLIC ${PROJECT_ROOT}/src/core/include)
target_compile_definitions(scheduler PUBLIC EBBINGHAUS_STRATEGY=${STRATEGY})
target_link_libraries(scheduler PUBLIC util)

# 核心层只编译一次，与桌面端使用完全相同的源文件。
add_library(core STATIC
    ${PROJECT_ROOT}/src/core/src/database/db.cpp
    ${PROJECT_ROOT}/src/core/src/database/cache_db.cpp
    ${PROJECT_ROOT}/src/core/src/database/user_db.cpp
    ${PROJECT_ROOT}/src/core/src/parser/parser.cpp
    ${PROJECT_ROOT}/src/core/src/render/sanitizer.cpp
    ${PROJECT_ROOT}/src/core/src/render/dictionary_style.cpp
    ${PROJECT_ROOT}/src/core/src/render/render.cpp
    ${PROJECT_ROOT}/src/core/src/word_service.cpp
)
target_include_directories(core PUBLIC ${PROJECT_ROOT}/src/core/include)
target_link_libraries(core
    PUBLIC scheduler util sqlite3
    PRIVATE gumbo json
)

find_library(ANDROID_LOG_LIBRARY log)

# JNI 层只做类型转换、线程附着与回调转发，不包含业务逻辑。
add_library(jni SHARED jni_bridge.cpp)
target_link_libraries(jni PRIVATE core ${ANDROID_LOG_LIBRARY})
