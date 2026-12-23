add_library(util STATIC src/util.cpp include/core/util.h)
target_include_directories(util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(scheduler STATIC
    src/scheduler/review_scheduler.cpp
    include/core/scheduler/review_scheduler.h)
target_include_directories(scheduler PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(scheduler PUBLIC EBBINGHAUS_STRATEGY=${STRATEGY})
target_link_libraries(scheduler PUBLIC util)

# 供测试分别验证两种策略：不随应用链接，避免与 scheduler 符号冲突
add_library(scheduler_retention STATIC EXCLUDE_FROM_ALL
    src/scheduler/review_scheduler.cpp
    include/core/scheduler/review_scheduler.h)
target_include_directories(scheduler_retention PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(scheduler_retention PUBLIC EBBINGHAUS_STRATEGY=RETENTION)
target_link_libraries(scheduler_retention PUBLIC util)

add_library(core STATIC
    src/database/db.cpp
    src/database/cache_db.cpp
    src/database/user_db.cpp
    src/parser/parser.cpp
    src/render/sanitizer.cpp
    src/render/dictionary_style.cpp
    src/render/render.cpp
    src/word_service.cpp
    include/core/database/cache_db.h
    include/core/database/db.h
    include/core/database/user_db.h
    include/core/parser/parser.h
    include/core/render/dictionary_style.h
    include/core/render/render.h
    include/core/render/sanitizer.h
    include/core/model.h
    include/core/platform.h
    include/core/word_service.h
)
target_include_directories(core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(core
    PUBLIC scheduler util sqlite3
    PRIVATE gumbo json
)
