#!/usr/bin/env bash
#
# Builds and runs only the ActiveTake unit tests (freeze_unit_tests).
#
#   Freeze/run-tests.sh                         run the Freeze tests
#   Freeze/run-tests.sh --gtest_filter='*ActiveTake*'
#
# Extra arguments are GoogleTest flags. Set SWS_TEST_BUILD_DIR to change the build
# directory (default: build-tests).

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${SWS_TEST_BUILD_DIR:-$root/build-tests}"

cmake -S "$root" -B "$build_dir" \
  -DSWS_BUILD_TESTS=ON \
  -DBUILD_SWS_PYTHON=OFF \
  -DCMAKE_BUILD_TYPE=Debug

cmake --build "$build_dir" --target freeze_unit_tests -j2 # --parallel

build_dir="$(cd "$build_dir" && pwd)"
cd "$build_dir/Freeze/tests"
exec ./freeze_unit_tests "$@"
