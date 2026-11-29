#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

if command -v cmake >/dev/null 2>&1; then
    cmake --preset linux-debug
    cmake --build --preset linux-debug
    if [[ "${1:-}" == "--test" ]]; then
        ctest --preset linux-debug
    fi
    exit 0
fi

mkdir -p build/bin
SOURCES=$(find src/contracts src/workflow src/capability src/drivers src/apps \
    src/engine src/application -name '*.cpp')

g++ -std=c++20 -O2 -Iinclude -Wall -Wextra \
    $SOURCES src/cli/args.cpp src/cli/output.cpp src/cli/commands.cpp src/cli/main.cpp \
    -o build/bin/ac

if [[ "${1:-}" == "--test" ]]; then
    g++ -std=c++20 -O2 -Iinclude -Wall -Wextra \
        -DAC_TEST_HOME="\"$PWD\"" \
        $SOURCES src/cli/args.cpp src/cli/output.cpp src/cli/commands.cpp tests/test_main.cpp \
        -o build/bin/ac_tests
    build/bin/ac_tests
fi

echo "built: build/bin/ac"
