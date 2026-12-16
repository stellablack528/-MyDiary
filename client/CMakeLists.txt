cmake_minimum_required(VERSION 3.21)
project(SoulHarbor VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Sql Network WebSockets Multimedia)
if(ANDROID AND Qt6_VERSION VERSION_GREATER_EQUAL "6.6")
  qt_policy(SET QTP0002 NEW)
endif()

set(SOURCES
  src/main.cpp
  src/audio/Soundscape.cpp
  src/audio/Soundscape.h
  src/Theme.cpp
  src/Theme.h
  src/database/Database.cpp
  src/database/Database.h
  src/models/DiaryEntry.h
  src/models/CapsuleReply.h
  src/models/MoodHistory.cpp
  src/models/MoodHistory.h
  src/network/ApiClient.cpp
  src/network/ApiClient.h
  src/network/CapsuleVault.cpp
  src/network/CapsuleVault.h
  src/network/ExchangeSocket.cpp
  src/network/ExchangeSocket.h
  src/network/SyncWorker.cpp
  src/network/SyncWorker.h
  src/platform/FormFactor.h
  src/views/CapsuleReplyDialog.cpp
  src/views/CapsuleReplyDialog.h
  src/views/TimeEchoPoster.cpp
  src/views/TimeEchoPoster.h
  src/views/CalendarView.cpp
  src/views/CalendarView.h
  src/views/EditorDialog.cpp
  src/views/EditorDialog.h
  src/views/MoodPicker.cpp
  src/views/MoodPicker.h
  src/views/MoodHistoryDialog.cpp
  src/views/MoodHistoryDialog.h
  src/views/SoundscapeDialog.cpp
  src/views/SoundscapeDialog.h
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

qt_add_executable(soulharbor ${SOURCES})
if(NOT ANDROID)
  target_sources(soulharbor PRIVATE
    src/companion/CompanionWindow.cpp
    src/companion/CompanionWindow.h)
endif()
if(WIN32)
  set_target_properties(soulharbor PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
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
qt_add_resources(soulharbor soundscape_audio PREFIX "/audio" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio" FILES
  assets/audio/fireside.wav assets/audio/window-rain.wav assets/audio/cafe-pages.wav
  assets/audio/wax-seal.wav assets/audio/sticky-paper.wav)

target_include_directories(soulharbor PRIVATE ../shared)
target_link_libraries(soulharbor PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network Qt6::WebSockets Qt6::Multimedia)

if(ANDROID)
  set_target_properties(soulharbor PROPERTIES
    QT_ANDROID_PACKAGE_NAME "app.soulharbor.diary"
    QT_ANDROID_APP_NAME "心屿日记"
    QT_ANDROID_APP_ICON "@drawable/soulharbor"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform/android"
    QT_ANDROID_VERSION_CODE 201
    QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
    QT_ANDROID_MIN_SDK_VERSION 28
    QT_ANDROID_TARGET_SDK_VERSION 35
  )
  if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a" OR CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64")
    target_link_options(soulharbor PRIVATE "-Wl,-z,max-page-size=16384")
  endif()
  set(SOULHARBOR_ANDROID_OPENSSL_DIR "" CACHE PATH "Android OpenSSL ssl_3 directory")
  set(android_ssl_dir "${SOULHARBOR_ANDROID_OPENSSL_DIR}/${CMAKE_ANDROID_ARCH_ABI}")
  if(NOT EXISTS "${android_ssl_dir}/libcrypto_3.so" OR NOT EXISTS "${android_ssl_dir}/libssl_3.so"
     OR NOT EXISTS "${SOULHARBOR_ANDROID_OPENSSL_DIR}/include/openssl/evp.h")
    message(FATAL_ERROR "Set SOULHARBOR_ANDROID_OPENSSL_DIR to the Android OpenSSL 3 ssl_3 directory.")
  endif()
  add_library(soulharbor-android-crypto SHARED IMPORTED)
  set_target_properties(soulharbor-android-crypto PROPERTIES
    IMPORTED_LOCATION "${android_ssl_dir}/libcrypto_3.so"
    INTERFACE_INCLUDE_DIRECTORIES "${SOULHARBOR_ANDROID_OPENSSL_DIR}/include")
  target_link_libraries(soulharbor PRIVATE soulharbor-android-crypto)
  set_property(TARGET soulharbor APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
    "${android_ssl_dir}/libcrypto_3.so"
    "${android_ssl_dir}/libssl_3.so")
  if(COMMAND qt_add_android_permission)
    qt_add_android_permission(soulharbor NAME android.permission.INTERNET)
  endif()
else()
  find_package(OpenSSL 1.1.1 REQUIRED COMPONENTS Crypto)
  target_link_libraries(soulharbor PRIVATE OpenSSL::Crypto)
  # 保留已有桌面安装的日记目录。
  set(SH_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../soul-harbor/data")
  string(REPLACE "\\" "/" SH_DATA_DIR "${SH_DATA_DIR}")
  target_compile_definitions(soulharbor PRIVATE SOUL_HARBOR_DATA_DIR="${SH_DATA_DIR}")
endif()

option(SOULHARBOR_BUILD_TESTS "Build the client integration tests" OFF)
if(SOULHARBOR_BUILD_TESTS AND NOT ANDROID)
  add_executable(soulharbor-sync-test
    tests/test_sync.cpp
    src/database/Database.cpp
    src/models/MoodHistory.cpp
    src/network/ApiClient.cpp
    src/network/ExchangeSocket.cpp
    src/network/SyncWorker.cpp
  )
  target_link_libraries(soulharbor-sync-test PRIVATE Qt6::Sql Qt6::Network Qt6::WebSockets)
  if(WIN32)
    target_link_libraries(soulharbor-sync-test PRIVATE crypt32)
  endif()
  if(MSVC)
    target_compile_options(soulharbor-sync-test PRIVATE /utf-8)
  endif()
  add_executable(soulharbor-scrapbook-test
    tests/test_scrapbook_history.cpp
    src/Theme.cpp
    src/views/ScrapbookView.cpp
    src/views/PenStrokeItem.cpp
  )
  target_link_libraries(soulharbor-scrapbook-test PRIVATE Qt6::Widgets)
  add_executable(soulharbor-mood-test
    tests/test_mood_history.cpp
    src/database/Database.cpp
    src/models/MoodHistory.cpp
  )
  target_link_libraries(soulharbor-mood-test PRIVATE Qt6::Core Qt6::Sql)
  if(MSVC)
    target_compile_options(soulharbor-scrapbook-test PRIVATE /utf-8)
    target_compile_options(soulharbor-mood-test PRIVATE /utf-8)
  endif()
endif()
