#!/bin/bash
# Воспроизводимая сборка Spectacle Plus (форк KDE Spectacle 23.08.5).
#   ./build.sh          — собрать
#   TESTS=1 ./build.sh  — собрать и прогнать тесты
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

PREFIX="${PREFIX:-$HOME/.local}"

cmake -B build -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j"$(nproc)"

if [ "${TESTS:-0}" = "1" ]; then
    (cd build && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)
fi