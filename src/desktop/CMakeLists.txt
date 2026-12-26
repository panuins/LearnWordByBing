find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network WebEngineWidgets)
# Linux 优先使用 Qt Multimedia 内置播放；缺失时桌面端回退 WebEngine WebView 播放
find_package(Qt6 QUIET COMPONENTS Multimedia)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

add_executable(desktop WIN32
    main.cpp
    crash_dump.cpp
    adapter/qt_platform.cpp
    adapter/word_adapter.cpp
    adapter/audio_player.cpp
    ui/main_window.cpp
    ui/main_window.ui
    resources/resources.qrc
    adapter/qt_platform.h adapter/word_adapter.h adapter/audio_player.h
    ui/main_window.h
    crash_dump.h
)
set_target_properties(desktop PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin"
)
target_include_directories(desktop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(desktop PRIVATE
    Qt6::Core Qt6::Widgets Qt6::Network Qt6::WebEngineWidgets
    core
)
if(Qt6Multimedia_FOUND)
    target_compile_definitions(desktop PRIVATE LWWB_HAVE_QT_MULTIMEDIA)
    target_link_libraries(desktop PRIVATE Qt6::Multimedia)
endif()
if(WIN32)
    target_link_libraries(desktop PRIVATE dbghelp imm32 winmm)
endif()
