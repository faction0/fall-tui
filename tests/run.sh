#!/usr/bin/env bash
# Builds the project and runs the test suite.
#
#   ./tests/run.sh            configure (if needed), build, run the tests
#   ./tests/run.sh --clean    wipe the build directory first
#
# The tests are also registered with CTest, so `ctest --test-dir build
# --output-on-failure` does the same thing once the project is configured.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build"

if [[ "${1:-}" == "--clean" ]]; then
  rm -rf "$BUILD"
fi

cmake -S "$ROOT" -B "$BUILD" > /dev/null
cmake --build "$BUILD" --parallel > /dev/null

"$BUILD/fall-tui-tests"
