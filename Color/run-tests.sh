#!/usr/bin/env bash
#
# Builds and runs only the Color unit tests (color_unit_tests).
#
#   Color/run-tests.sh                           run the Color tests
#   Color/run-tests.sh --gtest_filter='*Gradient*'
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

cmake --build "$build_dir" --target color_unit_tests -j2 #--parallel

build_dir="$(cd "$build_dir" && pwd)"
cd "$build_dir/Color/tests"
exec ./color_unit_tests "$@"
