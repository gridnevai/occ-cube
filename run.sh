#!/usr/bin/env bash
# Сборка (при необходимости) и запуск демо «Куб — Qt 6 + OpenCASCADE»
set -e
cd "$(dirname "$0")"

if [ ! -x build/occcube ] || [ -n "$(find src CMakeLists.txt -newer build/occcube 2>/dev/null)" ]; then
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j"$(nproc)"
fi

exec ./build/occcube "$@"
