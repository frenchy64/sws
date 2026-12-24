#!/usr/bin/env bash
#
# Builds and runs only the cfillion unit tests (cfillion_unit_tests).
#
#   cfillion/run-tests.sh                                  run the cfillion tests
#   cfillion/run-tests.sh --gtest_filter='*CopyRange*'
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

cmake --build "$build_dir" --target cfillion_unit_tests -j2 # --parallel

build_dir="$(cd "$build_dir" && pwd)"
cd "$build_dir/cfillion/tests"
exec ./cfillion_unit_tests "$@"
