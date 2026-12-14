cmake_minimum_required(VERSION 3.21)
project(SoulHarbor VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Network)

set(SOURCES
  src/main.cpp
  src/Theme.cpp
  src/Theme.h
  src/database/Database.cpp
  src/database/Database.h
  src/models/DiaryEntry.h
  src/network/ApiClient.cpp
  src/network/ApiClient.h
  src/views/CalendarView.cpp
  src/views/CalendarView.h
  src/views/EditorDialog.cpp
  src/views/EditorDialog.h
  src/views/MoodPicker.cpp
  src/views/MoodPicker.h
  src/views/JournalPaper.cpp
  src/views/JournalPaper.h
  src/views/EnvelopeWidget.cpp
  src/views/EnvelopeWidget.h
  src/views/ExchangePage.cpp
  src/views/ExchangePage.h
  src/views/HeroBanner.cpp
  src/views/HeroBanner.h
  src/views/EntryCardDelegate.cpp
  src/views/EntryCardDelegate.h
  src/views/PenStrokeItem.cpp
  src/views/PenStrokeItem.h
  src/views/AssetLibrary.cpp
  src/views/AssetLibrary.h
  src/views/ScrapbookView.cpp
  src/views/ScrapbookView.h
  src/MainWindow.cpp
  src/MainWindow.h
)

add_executable(soulharbor WIN32 ${SOURCES})
if(MSVC)
  target_compile_options(soulharbor PRIVATE /utf-8)
endif()
if(WIN32)
  enable_language(RC)
  target_sources(soulharbor PRIVATE assets/soulharbor.rc)
  target_include_directories(soulharbor PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets")
  target_link_libraries(soulharbor PRIVATE crypt32)
endif()
qt_add_resources(soulharbor diary_art PREFIX "/diary" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets" FILES
  assets/botanical.jpg assets/ocean.jpg assets/gingerbread.jpg assets/chevron.png assets/check.png
  assets/soulharbor.ico)

target_link_libraries(soulharbor PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network)

# 开发期默认数据目录：与 Web 版共用 soul-harbor/data（迁移现有 diary.sqlite）
set(SH_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../soul-harbor/data")
string(REPLACE "\\" "/" SH_DATA_DIR "${SH_DATA_DIR}")
target_compile_definitions(soulharbor PRIVATE SOUL_HARBOR_DATA_DIR="${SH_DATA_DIR}")
