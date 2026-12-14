#!/usr/bin/env bash
# Run in Debian/Ubuntu WSL. An explicit directory also works on native Linux.
set -euo pipefail

root=/mnt/e/Dev/Drogon
install_deps=false
while [[ $# -gt 0 ]]; do
  case "$1" in
    --install-deps)
      install_deps=true
      shift
      ;;
    --root)
      if [[ $# -lt 2 || "$2" != /* ]]; then
        echo '--root requires an absolute Linux path.' >&2
        exit 2
      fi
      root="$2"
      shift 2
      ;;
    --help)
      echo 'Usage: bash setup-drogon.sh [--install-deps] [--root /mnt/e/Dev/Drogon]'
      exit 0
      ;;
    *)
      echo "Unknown argument: $1" >&2
      exit 2
      ;;
  esac
done

if [[ "$root" == /mnt/e/* && ! -d /mnt/e ]]; then
  echo 'E: is not mounted at /mnt/e in this WSL distribution.' >&2
  exit 1
fi

if "$install_deps"; then
  if ! command -v apt-get >/dev/null; then
    echo '--install-deps requires Debian or Ubuntu.' >&2
    exit 1
  fi
  elevate=()
  if [[ $EUID -ne 0 ]]; then elevate=(sudo); fi
  "${elevate[@]}" apt-get update
  "${elevate[@]}" apt-get install -y --no-install-recommends \
    build-essential cmake git ca-certificates libjsoncpp-dev libssl-dev \
    libsqlite3-dev uuid-dev zlib1g-dev
fi

version=v1.9.13
revision=4c5430757ea5451a7c38fbbef4b4bef7dbb47f2f
upstream=https://github.com/drogonframework/drogon.git
mkdir -p -- "$root"
root=$(cd -- "$root" && pwd -P)
source="$root/source"
prefix="$root/install"

if [[ ! -e "$source" ]]; then
  git -c advice.detachedHead=false clone --branch "$version" --depth 1 \
    --recurse-submodules --shallow-submodules "$upstream" "$source"
fi
if [[ ! -e "$source/.git" ]] ||
   [[ "$(git -C "$source" rev-parse HEAD)" != "$revision" ]]; then
  echo "Expected Drogon $version in $source. Existing files were left in place." >&2
  exit 1
fi
git -C "$source" submodule update --init --recursive --depth 1

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
jobs="${CMAKE_BUILD_PARALLEL_LEVEL:-4}"

cmake -S "$source" -B "$work/build" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DBUILD_SHARED_LIBS=OFF -DBUILD_CTL=ON -DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF \
  -DBUILD_ORM=ON -DBUILD_SQLITE=ON -DBUILD_POSTGRESQL=OFF \
  -DBUILD_MYSQL=OFF -DBUILD_REDIS=OFF -DBUILD_BROTLI=OFF \
  -DBUILD_YAML_CONFIG=OFF -DBUILD_C-ARES=OFF
cmake --build "$work/build" --parallel "$jobs"
cmake --install "$work/build"

mkdir -p "$work/check"
cat > "$work/check/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.16)
project(CheckDrogon LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(SQLite3 REQUIRED)
find_package(Drogon 1.9.13 EXACT CONFIG REQUIRED)
add_executable(check-drogon main.cpp)
target_link_libraries(check-drogon PRIVATE Drogon::Drogon SQLite::SQLite3)
CMAKE
cat > "$work/check/main.cpp" <<'CPP'
#include <drogon/orm/DbClient.h>

#include <chrono>
#include <future>
#include <iostream>

int main() {
    std::promise<bool> completed;
    auto result = completed.get_future();
    auto database = drogon::orm::DbClient::newSqlite3Client("filename=:memory:", 1);
    database->execSqlAsync(
        "SELECT 1 AS ready",
        [&completed](const drogon::orm::Result &rows) {
            completed.set_value(rows.size() == 1 && rows[0]["ready"].as<int>() == 1);
        },
        [&completed](const drogon::orm::DrogonDbException &error) {
            std::cerr << error.base().what() << '\n';
            completed.set_value(false);
        });
    if (result.wait_for(std::chrono::seconds(10)) != std::future_status::ready ||
        !result.get()) {
        return 1;
    }
    std::cout << "Drogon async SQLite check passed.\n";
}
CPP
CMAKE_PREFIX_PATH="$prefix${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}" \
  cmake -S "$work/check" -B "$work/check-build"
cmake --build "$work/check-build" --parallel "$jobs"
"$work/check-build/check-drogon"

echo "Drogon $version installed in $prefix"
echo "For other projects, configure CMake with -DCMAKE_PREFIX_PATH=$prefix"
