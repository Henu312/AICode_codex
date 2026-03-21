cmake_minimum_required(VERSION 3.20)
project(ClipboardHistoryTool LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_definitions(UNICODE _UNICODE NOMINMAX)
if(MSVC)
    add_compile_options(/utf-8)
endif()

set(SRC_FILES
    src/main.cpp
    src/AppMain.cpp
    src/TrayModule.cpp
    src/ConfigModule.cpp
    src/ThemeManager.cpp
    src/StorageModule.cpp
    src/DBWriteQueue.cpp
    src/ClipboardListener.cpp
    src/HistoryPanel.cpp
    src/SettingsWindow.cpp
)

add_executable(ClipboardHistoryTool WIN32 ${SRC_FILES})
target_include_directories(ClipboardHistoryTool PRIVATE include)

if(WIN32)
    target_compile_definitions(ClipboardHistoryTool PRIVATE CLIPBOARD_TOOL_HAS_SQLITE=1)
    target_link_libraries(ClipboardHistoryTool PRIVATE winsqlite3)
endif()

target_link_libraries(ClipboardHistoryTool PRIVATE user32 shell32 gdi32 advapi32 gdiplus comctl32)
