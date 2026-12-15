cmake_minimum_required(VERSION 3.21)
project(SoulHarborServer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Drogon provides a separate SQLite find module. Resolve the standard target first.
find_package(SQLite3 3.38 REQUIRED)
find_package(Drogon 1.9.13 CONFIG REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)

add_executable(soulharbor-server
  src/main.cpp
  src/controllers/AuthController.cpp
  src/controllers/CapsuleController.cpp
  src/common/WordFilter.cpp
  src/controllers/ExchangeController.cpp
  src/controllers/ExchangeEvents.cpp
  src/middleware/AuthFilter.cpp
)
target_include_directories(soulharbor-server PRIVATE src/common ../shared)
target_link_libraries(soulharbor-server PRIVATE Drogon::Drogon SQLite::SQLite3 OpenSSL::Crypto)

configure_file(config.json config.json COPYONLY)
configure_file(schema.sql schema.sql COPYONLY)
configure_file(anonymous-words.txt anonymous-words.txt COPYONLY)

option(SOULHARBOR_BUILD_BENCHMARK "Build the local exchange load generator" OFF)
if(SOULHARBOR_BUILD_BENCHMARK)
  add_executable(soulharbor-loadgen bench/loadgen.cpp)
  target_link_libraries(soulharbor-loadgen PRIVATE Drogon::Drogon)
endif()
