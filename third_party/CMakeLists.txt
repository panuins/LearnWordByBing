# 所有第三方依赖均 vendored 固定版本，桌面 CMake 与 Android NDK CMake 使用同一份源码。
# 版本与许可证见各目录的 VERSION / LICENSE 与 README.md。

add_library(sqlite3 STATIC sqlite/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/sqlite/include)
target_compile_definitions(sqlite3 PRIVATE SQLITE_THREADSAFE=1 SQLITE_ENABLE_COLUMN_METADATA)

file(GLOB GUMBO_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/gumbo/src/*.c)
add_library(gumbo STATIC ${GUMBO_SOURCES})
target_include_directories(gumbo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/gumbo/src)
# MSVC 缺少 POSIX <strings.h>，提供最小兼容头（仅 MSVC，其他平台用系统头）。
if(MSVC)
  target_include_directories(gumbo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gumbo/compat)
endif()

add_library(json INTERFACE)
target_include_directories(json INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/json/include)

if(BUILD_TESTS)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  add_subdirectory(googletest EXCLUDE_FROM_ALL)
endif()
